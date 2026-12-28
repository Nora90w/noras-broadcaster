// Las piezas del motor: fuentes, escenas, lienzos, codificadores y salidas.
#pragma once
#include "base.h"
#include "gpu.h"
#include <condition_variable>
#include <deque>
#include <thread>
extern "C" {
#include <libavcodec/avcodec.h>
}

// ---- Fuentes
/// Lo que una fuente muestra en este cuadro.
struct Shot {
	Tex tex;
	bool solid = false; // sin opacidad: su cuarto canal no vale
	/// Mientras no cambie, la imagen es la misma y no hace falta dibujarla de nuevo. 0: no se sabe.
	uint64_t mark = 0;
	explicit operator bool() const { return bool(tex); }
};
/// Una marca que nadie más tiene.
uint64_t new_mark();
struct Line; // entrada de sonido al mezclador
class Source {
public:
	virtual ~Source() = default;
	/// Cambiaron los ajustes.
	virtual void update() {}
	/// Pasó a verse, o dejó de verse. Lo que no se ve no se captura.
	virtual void shown(bool) {}
	/// Imagen de este cuadro. Se llama solo si alguien la mira, con la tarjeta en uso.
	virtual Shot shoot(uint64_t) { return {}; }
	virtual void press(const Str &) {}
	Str id, kind, name;
	json settings = json::object();
	std::atomic<int> w{0}, h{0};
	std::shared_ptr<Line> line;
};
struct Kind {
	Str id, base, name;
	bool video = false, audio = false, hidden = false;
	json defaults = json::object();
	std::function<json(const json &settings, Source *)> fields;
	std::function<std::unique_ptr<Source>()> make;
};
std::vector<Kind> &kinds();
Kind *kind_of(const Str &id);
struct Register {
	explicit Register(Kind k) { kinds().push_back(std::move(k)); }
};
template<typename T> std::function<std::unique_ptr<Source>()> maker()
{
	return [] { return std::make_unique<T>(); };
}

constexpr int MAX_FPS = 1000;
// ---- Escenas y lienzos. Todo se toca con `world.lock`.
struct Item {
	Str id, from;
	double x = 0, y = 0, w = 0, h = 0, turn = 0;
	int left = 0, top = 0, right = 0, bottom = 0;
	enum class Fit { inside, fill, stretch, original } fit = Fit::inside;
	bool mirror = false, upside = false;
	Blend blend = Blend::normal;
	Scaling scaling = Scaling::automatic;
};
struct Effects;
struct Used {
	std::shared_ptr<Effects> effects; // filtros
	std::shared_ptr<Source> source;
	uint64_t frame = 0; // último cuadro en que se miró
	bool shown = false, global = false; // `global`: suena siempre, así que nunca descansa
	Shot shot;
	Str settings;
	int w = -1, h = -1;
};
struct Scene {
	Str canvas;
	std::vector<Item> items;
	Tex target; // cuando está dentro de otra
	uint64_t frame = 0, mark = 0; // `mark`: lo que hay dibujado, como en `Shot`
	bool busy = false;
};
class Feed;
struct Canvas {
	Str id;
	int w = 0, h = 0;
	Str scene, before; // `before`: la que sale durante la transición
	uint64_t since = 0;
	int ms = 0;
	Tex image, a, b;
	uint64_t frame = 0, mark = 0;
	std::vector<std::shared_ptr<Feed>> feeds;
};
struct World {
	std::recursive_mutex lock;
	std::map<Str, Used> sources;
	std::map<Str, Str> same; // fuente idéntica a otra: comparten la captura
	std::map<Str, Scene> scenes;
	std::map<Str, Canvas> canvases;
	Str main;
	json transition = json::object();
	std::atomic<bool> smooth{false}; // mezclar en cada cuadro todo lo que mostró la pantalla desde el anterior
	std::atomic<int> fps{60}, den{1}; // 60000/1001 son 59,94 cuadros por segundo
	double rate() const { return double(fps) / den; }
	uint64_t frame = 1;
};
extern World world;
void apply_state(const json &state);
void show_scene(const Str &canvas, const Str &scene, int ms);
Canvas &canvas_of(const Str &id);
Used *find_source(const Str &id);
/// Dibuja el lienzo si nadie lo hizo ya en este cuadro.
Texture &render(Canvas &c, uint64_t now);
/// Dibuja una escena suelta, para la vista previa del modo estudio.
Tex render_scene(const Str &id, uint64_t now);

// ---- Ritmo de video
struct Pace {
	std::atomic<uint64_t> frames{0}, late{0}, skipped{0};
	std::atomic<double> ms{0}, fps{0};
};
extern Pace pace;
void run_video(); // hilo que dibuja
void stop_video();
/// Con esto termina el motor si la tarjeta se reinició. La app lo distingue de un fallo.
constexpr int CARD_LOST = 3;
/// Lo que se dibuja además de los lienzos: las vistas previas.
void draw_views(uint64_t now);

using Frame = std::shared_ptr<AVFrame>;
Frame new_frame();
/// Paquete comprimido. Los tiempos van en microsegundos del reloj del sistema.
struct Coded {
	std::shared_ptr<AVPacket> data;
	int64_t pts = 0, dts = 0;
	bool video = false, key = false;
	int track = 0;
	uint64_t came = 0;
};
class Taker {
public:
	virtual ~Taker() = default;
	virtual void take(const Coded &p) = 0;
	virtual void broken(const Str &why) = 0;
};
/// Un codificador en su propio hilo. Lo comparten todas las salidas con las mismas opciones.
class Encoder {
public:
	virtual ~Encoder() = default;
	AVCodecContext *ctx = nullptr;
	void join(Taker *t, int track = 0);
	void leave(Taker *t);
	/// Pide que el próximo cuadro se pueda ver sin los anteriores.
	void ask_key() { want_key = true; }
	/// Lo cuenta cada envío: a qué hora tenía que salir lo que está mandando. 0 si va al día, `GONE` si se desconectó.
	virtual void sending(const void *, uint64_t) {}
	static constexpr uint64_t GONE = UINT64_MAX;

protected:
	void give(Coded &p);
	void fail(const Str &why);
	std::mutex takers_lock;
	std::vector<std::pair<Taker *, int>> takers;
	std::atomic<bool> want_key{false};
};
/// Un tamaño de salida de un lienzo, en NV12.
class Feed {
public:
	virtual ~Feed() = default;
	/// `mark`: la del lienzo. Si es la misma que la vez anterior, la imagen no cambió.
	virtual void draw(Texture &canvas, uint64_t ts, uint64_t mark) = 0;
	/// Si la tarjeta va tan atrasada que no cabe otro cuadro. Dibujarlo igual la atrasaría más.
	virtual bool full() { return false; }
	int w = 0, h = 0;
	std::atomic<int> users{0};
};
std::shared_ptr<Encoder> video_encoder(const Str &canvas, const Str &kind, int w, int h, int divide, const json &settings);
std::shared_ptr<Encoder> audio_encoder(const Str &kind, int track, int bitrate);
json encoder_kinds();
json encoder_fields(const Str &kind, const json &settings);
json encoder_defaults(const Str &kind);
/// Contadores de cuadros de un codificador de video.
uint64_t frames_of(const Encoder &e);

// ---- Salidas
void start_output(const json &in);
void stop_output(const Str &id, bool now);
void stop_all();
bool any_output();
/// El pedazo del escritorio que ocupa la ventana de la app cuando está al frente. Vacío si no lo está.
struct Box {
	long left, top, right, bottom;
};
Box own_window();
void output_stats(json &out);
void save_replay();
void pause_output(const Str &id, bool on);
void split_output(const Str &id);
extern Str temp_folder;

// ---- Vistas previas
extern std::atomic<uint64_t> previews_drawn;
extern std::atomic<bool> gaming;
bool watch_previews();
bool previews_seen();
/// Si en este momento se está usando el ratón sobre la vista previa.
bool editing();
void set_view(const json &in);
void drop_views();
void run_windows();
void stop_windows();
void screenshot(const json &in);

// ---- Enlaces y widgets
void set_sheet(const json &in);
uint64_t sheet_copied();

// ---- Formularios
void describe_kinds(json &out);
void describe_properties(const json &in, json &out);
void press_button(const json &in, json &out);
namespace form {
json toggle(const char *key, const char *name);
json whole(const char *key, const char *name, int min, int max, int step = 1, const char *unit = "", bool slider = false);
json real(const char *key, const char *name, double min, double max, double step, const char *unit = "", bool slider = false);
json words(const char *key, const char *name, const char *mode = "corto");
json note(const char *key, const char *name);
json path(const char *key, const char *name, const char *filter, const char *mode = "abrir");
json choice(const char *key, const char *name, json options, const char *value = "texto", bool free = false);
json option(const Str &name, json value);
json color(const char *key, const char *name, bool alpha = false);
json button(const char *key, const char *name);
json font(const char *key, const char *name);
json files(const char *key, const char *name, const char *filter);
json group(const char *key, const char *name, json fields, bool checkable = false);
}

// ---- Sonido
constexpr int RATE = 48000, BLOCK = 1024, TRACKS = 6;
void run_audio();
void stop_audio();
void set_monitor(const Str &name, const Str &device);
json monitor_devices();
json fonts();
void mix_scenes(uint64_t now);
void apply_audio(const Str &id, Source &s, const json &d, bool wanted);
void read_meters(const std::function<void(const Str &, float)> &f);
