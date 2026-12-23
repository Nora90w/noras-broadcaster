// Convierte el documento de estado en objetos de libobs y aplica solo las diferencias.
#include "motor.h"
#include <graphics/vec2.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <cmath>

World world;

Meter::~Meter()
{
	if (meter)
		obs_volmeter_destroy(meter);
}

static void metered(void *param, const float mag[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS], const float[MAX_AUDIO_CHANNELS])
{
	auto *m = static_cast<Meter *>(param);
	std::lock_guard<std::mutex> l(m->lock);
	for (int i = 0; i < MAX_AUDIO_CHANNELS; i++) {
		if (peak[i] > m->peak)
			m->peak = peak[i];
		m->magnitude = std::max(m->magnitude, mag[i]);
	}
}

Canvas &canvas_of(const Str &id)
{
	auto c = world.canvases.find(id);
	if (c == world.canvases.end())
		throw Problem{"Ese lienzo no existe."};
	return c->second;
}
obs_source_t *find_source(const Str &id)
{
	if (auto s = world.sources.find(id); s != world.sources.end())
		return s->second.source;
	if (auto s = world.scenes.find(id); s != world.scenes.end())
		return obs_scene_get_source(s->second.scene);
	return nullptr;
}

static obs_video_info video_for(uint32_t w, uint32_t h, uint32_t ow, uint32_t oh, int fps, int den)
{
	obs_video_info v = {};
	obs_get_video_info(&v);
	v.fps_num = fps, v.fps_den = den;
	v.base_width = w, v.base_height = h;
	v.output_width = ow & ~3u, v.output_height = oh & ~1u;
	return v;
}

// El lienzo guarda su propia referencia a cada escena: soltarla no basta, hay que quitarla.
static std::map<Str, Scene>::iterator drop_scene(std::map<Str, Scene>::iterator s)
{
	s->second.items.clear();
	if (s->second.scene)
		obs_source_remove(obs_scene_get_source(s->second.scene));
	return world.scenes.erase(s);
}

static void apply_canvases(obs_data_t *state)
{
	int fps = std::max(1, (int)num(state, "fps", 60)), den = std::max(1, (int)num(state, "fps_den", 1));
	if (fps / den > 1000 || fps < den)
		throw Problem{"Los fotogramas por segundo van de 1 a 1000."};
	std::set<Str> keep;
	bool first = true;
	each(state, "lienzos", [&](obs_data_t *d) {
		Str id = text(d, "id");
		uint32_t w = (uint32_t)std::clamp(num(d, "w", 1920), 64.0, 8192.0) & ~1u, h = (uint32_t)std::clamp(num(d, "h", 1080), 64.0, 8192.0) & ~1u;
		bool main = first;
		first = false;
		// Un lienzo apagado no se dibuja ni ocupa memoria de video.
		if (!main && !flag(d, "on", true))
			return;
		keep.insert(id);
		Canvas &c = world.canvases[id];
		bool same = c.canvas && c.width == w && c.height == h && fps == world.fps && den == world.den && !world.idle;
		if (same)
			return;
		if (any_output())
			throw Problem{"Detén la transmisión y la grabación para cambiar el tamaño o los fotogramas."};
		obs_video_info v = video_for(w, h, w, h, fps, den);
		if (main) {
			int r = obs_reset_video(&v);
			if (r != OBS_VIDEO_SUCCESS)
				throw Problem{"Tu tarjeta gráfica no aceptó ese tamaño."};
			c.canvas = obs_get_main_canvas();
			c.main = true;
		} else if (!c.canvas) {
			// El sonido ya lo mezcla el lienzo principal: aquí se duplicaría.
			// No puede ser privado: libobs no actualiza los privados al reiniciar el video y quedarían apuntando a memoria libre.
			c.canvas = obs_canvas_create(id.c_str(), &v, ACTIVATE | SCENE_REF);
			if (!c.canvas)
				throw Problem{"No pude crear el lienzo."};
		} else if (!obs_canvas_reset_video(c.canvas, &v))
			throw Problem{"Tu tarjeta gráfica no aceptó ese tamaño."};
		c.id = id, c.width = w, c.height = h;
	});
	world.fps = fps, world.den = den;
	world.idle = false;
	for (auto it = world.canvases.begin(); it != world.canvases.end();) {
		if (keep.count(it->first)) {
			++it;
			continue;
		}
		if (any_output())
			throw Problem{"Detén la transmisión y la grabación para quitar un lienzo."};
		for (auto s = world.scenes.begin(); s != world.scenes.end();)
			s = s->second.canvas == it->first ? drop_scene(s) : std::next(s);
		if (it->second.canvas && !it->second.main) {
			obs_canvas_set_channel(it->second.canvas, 0, nullptr);
			obs_canvas_remove(it->second.canvas);
		}
		it = world.canvases.erase(it);
	}
}

static void apply_filters(Source &s, obs_data_t *d)
{
	std::set<Str> keep;
	size_t at = 0;
	each(d, "filtros", [&](obs_data_t *f) {
		Str id = text(f, "id"), kind = text(f, "tipo"), settings = json(object(f, "ajustes"));
		keep.insert(id);
		Filter &x = s.filters[id];
		if (!x.source || x.kind != kind) {
			if (x.source)
				obs_source_filter_remove(s.source, x.source);
			x.source = obs_source_create_private(kind.c_str(), text(f, "nombre", kind.c_str()).c_str(), object(f, "ajustes"));
			if (!x.source)
				return;
			obs_source_filter_add(s.source, x.source);
		} else if (x.settings != settings)
			obs_source_reset_settings(x.source, object(f, "ajustes"));
		x.kind = kind, x.settings = settings;
		obs_source_set_enabled(x.source, flag(f, "on", true));
		// libobs guarda los filtros del último al primero.
		size_t n = obs_source_filter_count(s.source);
		if (obs_source_filter_get_index(s.source, x.source) != (int)std::min(at, n - 1))
			obs_source_filter_set_index(s.source, x.source, std::min(at, n - 1));
		at++;
	});
	for (auto it = s.filters.begin(); it != s.filters.end();) {
		if (keep.count(it->first)) {
			++it;
			continue;
		}
		if (it->second.source)
			obs_source_filter_remove(s.source, it->second.source);
		it = s.filters.erase(it);
	}
}

static void apply_audio(const Str &id, Source &s, obs_data_t *a)
{
	if (!(obs_source_get_output_flags(s.source) & OBS_SOURCE_AUDIO))
		return;
	obs_source_set_volume(s.source, (float)std::clamp(num(a, "volumen", 1), 0.0, 20.0));
	obs_source_set_muted(s.source, flag(a, "mudo"));
	obs_source_set_balance_value(s.source, (float)std::clamp(num(a, "balance", 0.5), 0.0, 1.0));
	obs_source_set_sync_offset(s.source, (int64_t)(num(a, "retraso") * 1000000));
	uint32_t flags = obs_source_get_flags(s.source) & ~OBS_SOURCE_FLAG_FORCE_MONO;
	obs_source_set_flags(s.source, flags | (flag(a, "mono") ? OBS_SOURCE_FLAG_FORCE_MONO : 0));
	// 0 no se escucha, 1 solo en los audífonos, 2 en los audífonos y en la transmisión.
	// Desde libobs 33 «solo en los audífonos» se logra sin mandarlo a ninguna pista.
	int m = (int)num(a, "escuchar");
	obs_source_set_audio_mixers(s.source, m == 1 ? 0 : (uint32_t)num(a, "pistas", 1));
	obs_source_set_monitoring_enabled(s.source, m > 0);
	if (!s.meter) {
		s.meter = std::make_unique<Meter>();
		s.meter->meter = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(s.meter->meter, metered, s.meter.get());
		obs_volmeter_attach_source(s.meter->meter, s.source);
	}
	(void)id;
}

#ifdef _WIN32
/// Con el servicio de captura de Windows apagado, el método moderno no entrega nada: en automático se usa el clásico.
static bool modern_capture_off()
{
	static const bool off = [] {
		DWORD start = 0, size = sizeof start;
		return RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\CaptureService", L"Start", RRF_RT_REG_DWORD, nullptr, &start, &size) == ERROR_SUCCESS && start == SERVICE_DISABLED;
	}();
	return off;
}
static void choose_method(const Str &kind, obs_data_t *settings)
{
	if ((kind == "monitor_capture" || kind == "window_capture") && obs_data_get_int(settings, "method") != 1 && modern_capture_off())
		obs_data_set_int(settings, "method", 1);
}
#endif
/// Dos capturas iguales, como las de una escena duplicada o las de horizontal y vertical, son una sola por dentro.
/// Gasta la mitad, y es obligatorio con los juegos: Windows deja que una sola captura se conecte a cada uno.
static Str capture_key(const Str &kind, const Str &settings, obs_data_t *d)
{
	static const std::set<Str> SHARED = {"game_capture", "window_capture", "monitor_capture", "xshm_input", "xshm_input_v2", "xcomposite_input"};
	if (!SHARED.count(kind))
		return "";
	Str key = kind + settings + json(object(d, "audio"));
	each(d, "filtros", [&](obs_data_t *f) { key += text(f, "tipo") + (flag(f, "on", true) ? "1" : "0") + json(object(f, "ajustes")); });
	return key;
}
static void apply_sources(obs_data_t *state)
{
	std::set<Str> keep;
	std::map<Str, Str> captures;
	std::vector<obs_source_t *> global;
	each(state, "fuentes", [&](obs_data_t *d) {
		Str id = text(d, "id"), kind = text(d, "tipo"), name = text(d, "nombre", id.c_str());
		OBSDataAutoRelease settings = object(d, "ajustes");
#ifdef _WIN32
		choose_method(kind, settings);
#endif
		// Sin este límite un juego a 300 fps se copia hasta 120 veces por segundo para un directo de 60.
		if (gaming && kind == "game_capture")
			obs_data_set_bool(settings, "limit_framerate", true);
		Str key = json(settings);
		keep.insert(id);
		Source &s = world.sources[id];
		if (Str c = capture_key(kind, key, d); !c.empty()) {
			auto [first, own] = captures.try_emplace(c, id);
			if (!own) {
				if (obs_source_t *o = world.sources[first->second].source; o && s.source != o) {
					s.filters.clear();
					s.meter.reset();
					s.source = obs_source_get_ref(o);
				}
				s.same = first->second, s.kind = kind, s.settings = key;
				return;
			}
		}
		if (!s.same.empty()) {
			// Dejó de ser igual a la otra: necesita su propia captura.
			s.same.clear();
			s.source = nullptr;
		}
		if (!s.source || s.kind != kind) {
			s.filters.clear();
			s.meter.reset();
			s.source = obs_source_create_private(kind.c_str(), name.c_str(), settings);
			if (!s.source) {
				world.sources.erase(id);
				event("aviso", [&](obs_data_t *e) {
					obs_data_set_string(e, "fuente", id.c_str());
					obs_data_set_string(e, "texto", ("No pude crear «" + name + "» en este equipo.").c_str());
				});
				return;
			}
		} else {
			if (s.settings != key)
				obs_source_reset_settings(s.source, settings);
			if (name != obs_source_get_name(s.source))
				obs_source_set_name(s.source, name.c_str());
		}
		s.kind = kind, s.settings = key;
		apply_filters(s, d);
		apply_audio(id, s, object(d, "audio"));
		s.global = flag(d, "global");
		if (s.global)
			global.push_back(s.source);
	});
	// Los sonidos generales suenan en todas las escenas. El canal 0 es la imagen.
	for (uint32_t i = 1; i < MAX_CHANNELS; i++) {
		obs_source_t *want = i <= global.size() ? global[i - 1] : nullptr;
		OBSSourceAutoRelease now = obs_get_output_source(i);
		if (now != want)
			obs_set_output_source(i, want);
	}
	for (auto it = world.sources.begin(); it != world.sources.end();) {
		if (keep.count(it->first)) {
			++it;
			continue;
		}
		for (auto &[_, s] : world.scenes)
			for (auto i = s.items.begin(); i != s.items.end();) {
				if (s.from[i->first] == it->first) {
					obs_sceneitem_remove(i->second);
					i = s.items.erase(i);
				} else
					++i;
			}
		it = world.sources.erase(it);
	}
}

static void place(obs_sceneitem_t *item, obs_data_t *d)
{
	static const std::map<Str, obs_bounds_type> FIT = {
		{"dentro", OBS_BOUNDS_SCALE_INNER}, {"llenar", OBS_BOUNDS_SCALE_OUTER}, {"estirar", OBS_BOUNDS_STRETCH}, {"original", OBS_BOUNDS_MAX_ONLY}};
	static const std::map<Str, obs_blending_type> BLEND = {{"normal", OBS_BLEND_NORMAL}, {"sumar", OBS_BLEND_ADDITIVE}, {"restar", OBS_BLEND_SUBTRACT}, {"trama", OBS_BLEND_SCREEN},
		{"multiplicar", OBS_BLEND_MULTIPLY}, {"aclarar", OBS_BLEND_LIGHTEN}, {"oscurecer", OBS_BLEND_DARKEN}};
	static const std::map<Str, obs_scale_type> SCALE = {{"auto", OBS_SCALE_DISABLE}, {"punto", OBS_SCALE_POINT}, {"bilineal", OBS_SCALE_BILINEAR}, {"bicubico", OBS_SCALE_BICUBIC}, {"lanczos", OBS_SCALE_LANCZOS}, {"area", OBS_SCALE_AREA}};
	auto pick = [](auto &map, const Str &k, auto def) {
		auto i = map.find(k);
		return i == map.end() ? def : i->second;
	};
	double w = std::max(1.0, num(d, "w", 100)), h = std::max(1.0, num(d, "h", 100));
	obs_transform_info t = {};
	// Gira sobre su centro.
	t.alignment = OBS_ALIGN_CENTER;
	t.bounds_alignment = OBS_ALIGN_CENTER;
	vec2_set(&t.pos, (float)(num(d, "x") + w / 2), (float)(num(d, "y") + h / 2));
	vec2_set(&t.scale, flag(d, "espejo") ? -1.f : 1.f, flag(d, "volteo") ? -1.f : 1.f);
	vec2_set(&t.bounds, (float)w, (float)h);
	t.rot = (float)num(d, "giro");
	t.bounds_type = pick(FIT, text(d, "encaje"), OBS_BOUNDS_SCALE_INNER);
	t.crop_to_bounds = t.bounds_type == OBS_BOUNDS_SCALE_OUTER;
	obs_sceneitem_crop c = {(int)num(d, "izq"), (int)num(d, "arr"), (int)num(d, "der"), (int)num(d, "aba")};
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_info2(item, &t);
	obs_sceneitem_set_crop(item, &c);
	obs_sceneitem_set_visible(item, flag(d, "on", true));
	obs_sceneitem_set_locked(item, flag(d, "fijo"));
	obs_sceneitem_set_blending_mode(item, pick(BLEND, text(d, "mezcla"), OBS_BLEND_NORMAL));
	obs_sceneitem_set_scale_filter(item, pick(SCALE, text(d, "escala"), OBS_SCALE_DISABLE));
	obs_sceneitem_defer_update_end(item);
}

static void apply_scenes(obs_data_t *state)
{
	std::set<Str> keep;
	// Primero todas las escenas: una puede estar dentro de otra.
	each(state, "escenas", [&](obs_data_t *d) {
		Str id = text(d, "id"), canvas = text(d, "lienzo");
		auto c = world.canvases.find(canvas);
		if (c == world.canvases.end())
			return;
		keep.insert(id);
		Scene &s = world.scenes[id];
		if (!s.scene || s.canvas != canvas) {
			s.items.clear();
			if (s.scene)
				obs_source_remove(obs_scene_get_source(s.scene));
			// El nombre interno es el id, porque dos escenas se pueden llamar igual.
			s.scene = obs_canvas_scene_create(c->second.canvas, id.c_str());
			s.canvas = canvas;
		}
	});
	each(state, "escenas", [&](obs_data_t *d) {
		auto found = world.scenes.find(text(d, "id"));
		if (found == world.scenes.end())
			return;
		Scene &s = found->second;
		std::set<Str> here;
		std::vector<obs_sceneitem_t *> order;
		each(d, "elementos", [&](obs_data_t *i) {
			Str id = text(i, "id"), from = text(i, "fuente");
			obs_source_t *source = find_source(from);
			if (!source)
				return;
			OBSSceneItem &item = s.items[id];
			if (item && (s.from[id] != from || obs_sceneitem_get_source(item) != source)) {
				obs_sceneitem_remove(item);
				item = nullptr;
			}
			if (!item) {
				item = obs_scene_add(s.scene, source);
				// libobs se niega si una escena termina dentro de sí misma.
				if (!item) {
					s.items.erase(id);
					return;
				}
				s.from[id] = from;
			}
			here.insert(id);
			place(item, i);
			order.push_back(item);
		});
		for (auto it = s.items.begin(); it != s.items.end();) {
			if (here.count(it->first)) {
				++it;
				continue;
			}
			obs_sceneitem_remove(it->second);
			s.from.erase(it->first);
			it = s.items.erase(it);
		}
		obs_scene_reorder_items(s.scene, order.data(), order.size());
	});
	for (auto it = world.scenes.begin(); it != world.scenes.end();)
		it = keep.count(it->first) ? std::next(it) : drop_scene(it);
}

static obs_source_t *channel(Canvas &c)
{
	return c.main ? obs_get_output_source(0) : obs_canvas_get_channel(c.canvas, 0);
}
static void set_channel(Canvas &c, obs_source_t *s)
{
	c.main ? obs_set_output_source(0, s) : obs_canvas_set_channel(c.canvas, 0, s);
}

static void apply_transitions(obs_data_t *state)
{
	OBSDataAutoRelease t = object(state, "transicion");
	Str kind = text(t, "tipo", "fade_transition"), key = kind + json(object(t, "ajustes"));
	for (auto &[id, c] : world.canvases) {
		if (c.transition && c.transition_key == key)
			continue;
		OBSSourceAutoRelease made = obs_source_create_private(kind.c_str(), "transicion", object(t, "ajustes"));
		if (!made)
			made = obs_source_create_private("cut_transition", "transicion", nullptr);
		obs_transition_set_size(made, c.width, c.height);
		obs_transition_set_scale_type(made, OBS_TRANSITION_SCALE_ASPECT);
		if (auto s = world.scenes.find(c.scene); s != world.scenes.end())
			obs_transition_set(made, obs_scene_get_source(s->second.scene));
		set_channel(c, made);
		c.transition = std::move(made);
		c.transition_key = key;
	}
}

void show_scene(const Str &canvas, const Str &scene, int ms)
{
	Canvas &c = canvas_of(canvas);
	auto s = world.scenes.find(scene);
	if (s == world.scenes.end() || s->second.canvas != canvas)
		throw Problem{"Esa escena no existe."};
	obs_source_t *to = obs_scene_get_source(s->second.scene);
	OBSSourceAutoRelease now = channel(c);
	if (now != c.transition)
		set_channel(c, c.transition);
	if (ms <= 0 || c.scene.empty())
		obs_transition_set(c.transition, to);
	else if (c.scene != scene)
		obs_transition_start(c.transition, OBS_TRANSITION_MODE_AUTO, (uint32_t)ms, to);
	c.scene = scene;
}

void apply_state(obs_data_t *state)
{
	gaming = flag(state, "juego");
	apply_canvases(state);
	apply_sources(state);
	apply_scenes(state);
	apply_transitions(state);
	// La escena que se ve en cada lienzo. Si cambió, pasa con la transición elegida.
	each(state, "lienzos", [&](obs_data_t *d) {
		Str id = text(d, "id"), scene = text(d, "escena");
		auto c = world.canvases.find(id);
		if (c != world.canvases.end() && world.scenes.count(scene) && c->second.scene != scene)
			show_scene(id, scene, (int)num(object(state, "transicion"), "ms", 300));
	});
}

/// Con la ventana escondida y nada en marcha, el motor dibuja 10 cuadros por segundo. Con menos, despertar tardaría: hay que esperar el cuadro en curso.
void set_idle(bool idle)
{
	if (idle == world.idle || world.canvases.empty() || (idle && any_output()))
		return;
	// Los demás lienzos siguen el ritmo del principal: libobs los reinicia con él.
	for (auto &[_, c] : world.canvases)
		if (c.main) {
			obs_video_info v = video_for(c.width, c.height, c.width, c.height, idle ? 10 : world.fps, idle ? 1 : world.den);
			obs_reset_video(&v);
		}
	world.idle = idle;
}

void clear_world()
{
	std::lock_guard<std::recursive_mutex> l(world.lock);
	for (uint32_t i = 0; i < MAX_CHANNELS; i++)
		obs_set_output_source(i, nullptr);
	for (auto s = world.scenes.begin(); s != world.scenes.end();)
		s = drop_scene(s);
	for (auto &[_, c] : world.canvases)
		if (!c.main && c.canvas) {
			obs_canvas_set_channel(c.canvas, 0, nullptr);
			obs_canvas_remove(c.canvas);
		}
	world.sources.clear();
	world.canvases.clear();
}
