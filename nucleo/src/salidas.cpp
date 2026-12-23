// Transmisiones, grabaciones y repetición. Las salidas iguales comparten un solo codificador.
#include "salidas.h"
#include "../../motor/src/rtmp.h"
#include <algorithm>
#include <ctime>
#include <filesystem>
extern "C" {
#include <libavutil/opt.h>
}

Str temp_folder;
static constexpr double MAX_DELAY = 300;
static std::recursive_mutex lock;
static std::map<Str, std::shared_ptr<Output>> outs;

// ---- Lo común
void Output::say(const char *state, json more)
{
	more["salida"] = id, more["estado"] = state;
	if (!path.empty())
		more["archivo"] = path;
	event("salida", std::move(more));
}
void Output::finish(const Str &error, const Str &detail)
{
	if (done.exchange(true))
		return;
	say("detenida", {{"error", error}, {"detalle", detail}});
}
bool Output::begin(Str &)
{
	video->join(this);
	int n = 0;
	for (auto &a : audio)
		a->join(this, n++);
	return true;
}
void Output::detach()
{
	if (video)
		video->leave(this);
	for (auto &a : audio)
		a->leave(this);
}

/// Un archivo o una conexión de red abierta con libavformat.
struct Mux {
	AVFormatContext *f = nullptr;
	AVPacket *packet = av_packet_alloc();
	std::vector<AVBSFContext *> filters;
	bool open = false;
	int64_t base = INT64_MIN, end = 0;
	std::atomic<uint64_t> bytes{0};

	~Mux()
	{
		close();
		av_packet_free(&packet);
	}
	bool start(const Str &url, const char *format, const Output &o, Str &why)
	{
		auto bad = [&](int r) {
			char s[AV_ERROR_MAX_STRING_SIZE] = "";
			av_strerror(r, s, sizeof s);
			why = s;
			close();
			return false;
		};
		int r = avformat_alloc_output_context2(&f, nullptr, format, url.c_str());
		if (r < 0)
			return bad(r);
		std::vector<const Encoder *> all{o.video.get()};
		for (auto &a : o.audio)
			all.push_back(a.get());
		bool ts = !strcmp(format, "mpegts");
		for (const Encoder *e : all) {
			AVStream *s = avformat_new_stream(f, nullptr);
			avcodec_parameters_from_context(s->codecpar, e->ctx);
			s->time_base = e == o.video.get() ? AVRational{1, 90000} : e->ctx->time_base;
			s->avg_frame_rate = e->ctx->framerate;
			if (s->codecpar->codec_id == AV_CODEC_ID_HEVC && (!strcmp(format, "mp4") || !strcmp(format, "mov")))
				s->codecpar->codec_tag = MKTAG('h', 'v', 'c', '1');
			AVBSFContext *b = nullptr;
			// En TS cada cuadro clave lleva los datos para empezar a ver ahí.
			if (ts && e == o.video.get() && s->codecpar->codec_id != AV_CODEC_ID_AV1 && av_bsf_alloc(av_bsf_get_by_name("dump_extra"), &b) >= 0) {
				avcodec_parameters_copy(b->par_in, s->codecpar);
				b->time_base_in = s->time_base;
				av_bsf_init(b);
			}
			filters.push_back(b);
		}
		AVDictionary *d = nullptr;
		// Se puede abrir aunque el equipo se apague de golpe, y al cerrarlo queda como un archivo normal.
		if (!strcmp(format, "mp4") || !strcmp(format, "mov"))
			av_dict_set(&d, "movflags", "+hybrid_fragmented+frag_keyframe+empty_moov+delay_moov", 0);
		if (!strcmp(format, "flv"))
			av_dict_set(&d, "flvflags", "add_keyframe_index", 0);
		if (!(f->oformat->flags & AVFMT_NOFILE) && (r = avio_open(&f->pb, url.c_str(), AVIO_FLAG_WRITE)) < 0) {
			av_dict_free(&d);
			return bad(r);
		}
		f->max_interleave_delta = 2000000;
		r = avformat_write_header(f, &d);
		av_dict_free(&d);
		if (r < 0)
			return bad(r);
		return open = true;
	}
	bool write(const Coded &p, int64_t shift)
	{
		AVStream *s = f->streams[p.video ? 0 : p.track + 1];
		av_packet_ref(packet, p.data.get());
		AVRational us = {1, 1000000};
		packet->stream_index = s->index;
		packet->pts = av_rescale_q(p.pts - shift, us, s->time_base), packet->dts = av_rescale_q(p.dts - shift, us, s->time_base);
		packet->duration = av_rescale_q(packet->duration, p.video ? AVRational{1, 1} : AVRational{1, RATE}, s->time_base);
		if (p.video)
			packet->duration = 0;
		packet->time_base = s->time_base;
		packet->pos = -1;
		bytes += uint64_t(packet->size);
		if (AVBSFContext *b = filters[size_t(s->index)]) {
			av_bsf_send_packet(b, packet);
			if (av_bsf_receive_packet(b, packet) < 0)
				return true;
		}
		return av_interleaved_write_frame(f, packet) >= 0;
	}
	bool close()
	{
		bool ok = true;
		if (!f)
			return ok;
		if (open)
			ok = av_write_trailer(f) >= 0;
		for (AVBSFContext *&b : filters)
			av_bsf_free(&b);
		filters.clear();
		if (!(f->oformat->flags & AVFMT_NOFILE))
			avio_closep(&f->pb);
		avformat_free_context(f);
		f = nullptr, open = false;
		return ok;
	}
};

static const char *format_of(const Str &ext) { return ext == "mp4" ? "mp4" : ext == "mov" ? "mov" : ext == "ts" ? "mpegts" : ext == "flv" ? "flv" : "matroska"; }
static Str dated(const char *format)
{
	char s[128];
	time_t t = time(nullptr);
	strftime(s, sizeof s, format, localtime(&t));
	return s;
}

// ---- Archivos y SRT o RIST: un hilo propio, para que un disco o una red lenta no frene a nadie
class Recorder : public Output {
public:
	bool live = false;
	double split = 0;
	Str ext = "mkv", folder;
	~Recorder() override
	{
		detach();
		{
			std::lock_guard<std::mutex> l(queue_lock);
			quit = true;
		}
		news.notify_all();
		if (thread.joinable())
			thread.join();
	}
	bool begin(Str &why) override
	{
		if (!live && !mux.start(path, format_of(ext), *this, why)) {
			why = "No pude escribir en esa carpeta: " + why;
			return false;
		}
		thread = std::thread([this] { run(); });
		return Output::begin(why);
	}
	void take(const Coded &p) override
	{
		{
			std::lock_guard<std::mutex> l(queue_lock);
			if (quit || done)
				return;
			queue.push_back(p);
			held += size_t(p.data->size);
			// Medio giga sin poder escribir: el disco o la red no dan más.
			if (held > (512u << 20)) {
				queue.clear(), held = 0;
				broke = live ? "Se perdió la conexión." : "El disco no alcanza a guardar la grabación.";
			}
		}
		news.notify_one();
	}
	void broken(const Str &why) override
	{
		std::lock_guard<std::mutex> l(queue_lock);
		broke = why;
		news.notify_one();
	}
	void stop(bool now) override
	{
		if (!stopping.exchange(true)) {
			say("deteniendo");
			std::lock_guard<std::mutex> l(queue_lock);
			stop_at = int64_t(now_ns() / 1000);
		}
		if (now) {
			std::lock_guard<std::mutex> l(queue_lock);
			quit = true;
		}
		news.notify_one();
	}
	void pause(bool on) override
	{
		{
			std::lock_guard<std::mutex> l(queue_lock);
			if (on == paused)
				return;
			paused = on;
			(on ? pause_at : resume_at) = int64_t(now_ns() / 1000);
			if (on)
				resume_at = INT64_MAX;
			marks.push_back({on, int64_t(now_ns() / 1000)});
		}
		if (!on)
			video->ask_key();
		say(on ? "pausada" : "activa");
	}
	void cut() override
	{
		want_cut = true;
		video->ask_key();
	}
	uint64_t bytes() override { return total + mux.bytes; }
	uint64_t frames() override { return count; }

private:
	struct Mark {
		bool pause;
		int64_t at;
	};
	void run()
	{
		name_thread("nora-archivo");
		Str why;
		if (live && !mux.start(path, "mpegts", *this, why)) {
			detach();
			finish("No pude conectar con el servidor.", why);
			return;
		}
		say("activa");
		int seen_end = 0;
		uint64_t give_up = 0;
		for (;;) {
			Coded p;
			{
				std::unique_lock<std::mutex> l(queue_lock);
				news.wait_for(l, std::chrono::milliseconds(200), [&] { return !queue.empty() || quit || !broke.empty(); });
				if (!broke.empty()) {
					Str b = broke;
					l.unlock();
					return end(b);
				}
				if (quit)
					break;
				if (stopping && !give_up)
					give_up = now_ns() + 5 * SEC;
				if (give_up && now_ns() > give_up)
					break;
				if (queue.empty())
					continue;
				p = queue.front();
				queue.pop_front();
				held -= size_t(p.data->size);
			}
			// Termina cuando cada pista llegó al momento en que se pidió parar.
			if (stopping && p.dts >= stop_at) {
				seen_end |= 1 << (p.video ? 0 : p.track + 1);
				if (seen_end == (1 << (audio.size() + 1)) - 1)
					break;
				if (p.pts >= stop_at)
					continue;
			}
			if (!put(p))
				return end(live ? "Se perdió la conexión." : "No pude seguir escribiendo el archivo. Revisa el espacio del disco.");
		}
		end("");
	}
	bool put(const Coded &p)
	{
		if (!place(p))
			return false;
		// Al reanudar, el sonido llega antes que el cuadro clave: lo que ya había sonado va detrás de él.
		if (!holding && !early.empty())
			for (const Coded &x : std::exchange(early, {}))
				if (x.pts >= resumed && !place(x))
					return false;
		return true;
	}
	bool place(const Coded &p)
	{
		// Pausa: lo que cae dentro se descarta y lo que sigue se pega a continuación.
		{
			std::lock_guard<std::mutex> l(queue_lock);
			while (!marks.empty() && !holding && marks.front().pause && p.dts >= marks.front().at)
				holding = true, held_from = marks.front().at, marks.pop_front();
			// Lo que el codificador aún debía de antes de la pausa sí se guarda.
			if (holding && p.dts >= held_from) {
				// El cuadro clave pedido puede ser el que ya estaba en camino, un poco anterior al aviso.
				bool near = !marks.empty() && !marks.front().pause && p.pts >= std::max(held_from, marks.front().at - 200000);
				if (near && !p.video)
					early.push_back(p);
				if (!near || !p.video || !p.key)
					return true;
				// El video sigue justo detrás del último cuadro guardado, sin encimarse.
				gap = tail_step > 0 ? p.dts - tail - tail_step : gap + p.pts - held_from;
				resumed = p.pts;
				holding = false, marks.pop_front();
			}
		}
		if (!p.video && p.pts < resumed)
			return true;
		// Todo empieza en un cuadro clave; el sonido de antes no se guarda.
		if (mux.base == INT64_MIN) {
			if (!p.video || !p.key)
				return true;
			mux.base = p.pts;
			begun = p.pts;
		}
		bool time = split > 0 && double(p.pts - begun) >= split * 1e6;
		if (p.video && !p.key && time && !asked)
			asked = true, video->ask_key();
		if (p.video && p.key && !live && (time || want_cut.exchange(false)) && p.pts > begun) {
			asked = false;
			total += mux.bytes, mux.bytes = 0;
			mux.close();
			event("salida", {{"salida", id}, {"estado", "cortada"}, {"archivo", path}});
			Str why;
			path = folder + "/Nora " + dated("%Y-%m-%d %H-%M-%S") + "." + ext;
			if (!mux.start(path, format_of(ext), *this, why))
				return false;
			mux.base = p.pts - gap, begun = p.pts, gap = 0;
			mux.base = p.pts;
			say("activa");
		}
		if (p.pts - gap < mux.base)
			return true;
		if (p.video) {
			if (int64_t t = p.dts - gap; count++ && t > tail)
				tail_step = t - tail, tail = t;
			else
				tail = t;
		}
		return mux.write(p, mux.base + gap);
	}
	void end(const Str &error)
	{
		detach();
		bool ok = mux.close();
		finish(error.empty() && !ok ? "No pude cerrar bien el archivo." : error, "");
	}
	Mux mux;
	std::thread thread;
	std::mutex queue_lock;
	std::condition_variable news;
	std::deque<Coded> queue;
	std::deque<Mark> marks;
	std::vector<Coded> early;
	size_t held = 0;
	Str broke;
	bool quit = false, paused = false, holding = false, asked = false;
	std::atomic<bool> stopping{false}, want_cut{false};
	std::atomic<uint64_t> count{0}, total{0};
	int64_t stop_at = INT64_MAX, pause_at = 0, resume_at = 0, held_from = 0, gap = 0, tail = 0, tail_step = 0, resumed = INT64_MIN, begun = 0;
};

// ---- Repetición
class Replay : public Output {
public:
	Str folder, ext = "mp4";
	double seconds = 30;
	size_t top = 512u << 20;
	~Replay() override
	{
		detach();
		if (writer.joinable())
			writer.join();
	}
	bool begin(Str &why) override
	{
		Output::begin(why);
		say("activa");
		return true;
	}
	void take(const Coded &p) override
	{
		std::lock_guard<std::mutex> l(held_lock);
		held.push_back(p);
		size += size_t(p.data->size);
		// Se suelta de a un tramo entero, para empezar siempre en un cuadro clave.
		for (;;) {
			size_t next = 1;
			while (next < held.size() && !(held[next].video && held[next].key))
				next++;
			if (next >= held.size() || (size < top && double(p.dts - held[next].dts) < seconds * 1e6))
				break;
			for (size_t i = 0; i < next; i++)
				size -= size_t(held[i].data->size);
			held.erase(held.begin(), held.begin() + long(next));
		}
	}
	void broken(const Str &why) override { failed = why; }
	void stop(bool) override
	{
		detach();
		finish(failed, "");
	}
	void save()
	{
		std::vector<Coded> all;
		{
			std::lock_guard<std::mutex> l(held_lock);
			all.assign(held.begin(), held.end());
		}
		if (writer.joinable())
			writer.join();
		writer = std::thread([this, all = std::move(all)] {
			Mux m;
			Str why, to = folder + "/Repeticion " + dated("%Y-%m-%d %H-%M-%S") + "." + ext;
			if (!m.start(to, format_of(ext), *this, why)) {
				event("aviso", {{"texto", "No pude guardar la repetición: " + why}});
				return;
			}
			int64_t base = INT64_MIN;
			for (const Coded &p : all) {
				if (base == INT64_MIN && p.video && p.key)
					base = p.pts;
				if (base != INT64_MIN && p.pts >= base)
					m.write(p, base);
			}
			if (m.close())
				event("repeticion", {{"archivo", to}});
		});
	}

private:
	std::mutex held_lock;
	std::deque<Coded> held;
	size_t size = 0;
	std::thread writer;
	Str failed;
};

// ---- Órdenes
static void sweep()
{
	std::erase_if(outs, [](auto &o) { return o.second->done.load(); });
}
bool any_output()
{
	std::lock_guard<std::recursive_mutex> l(lock);
	sweep();
	return !outs.empty();
}
void start_output(const json &in)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	sweep();
	Str id = text(in, "salida"), url = text(in, "url"), path = text(in, "archivo"), kind = text(in, "clase", "directo");
	if (outs.count(id))
		throw Problem{"Esa salida ya está en marcha."};
	Canvas &c = canvas_of(text(in, "lienzo"));
	bool rtmp = url.rfind("rtmp", 0) == 0;
	std::shared_ptr<Output> o;
	if (kind == "repeticion") {
		auto r = std::make_shared<Replay>();
		r->folder = text(in, "carpeta"), r->ext = text(in, "formato", "mp4"), r->seconds = num(in, "segundos", 30), r->top = size_t(num(in, "mb", 512)) << 20;
		o = r;
	} else if (kind == "directo" && rtmp) {
		if (!Rtmp::available())
			throw Problem{"Falta la biblioteca de red (libcurl) para transmitir."};
		o = make_sender(url, text(in, "clave"), uint32_t(std::clamp(num(in, "retraso"), 0.0, MAX_DELAY)), whole(in, "reintentos", 100), std::max(1, whole(in, "espera", 3)));
	} else {
		auto r = std::make_shared<Recorder>();
		r->live = kind == "directo";
		r->path = r->live ? url : path;
		r->ext = path.substr(path.find_last_of('.') + 1), r->folder = path.substr(0, path.find_last_of('/'));
		r->split = num(in, "cortar_min") * 60;
		o = r;
	}
	o->id = id, o->canvas = c.id;
	const json &v = object(in, "video"), &a = object(in, "sonido");
	o->video = video_encoder(c.id, text(v, "tipo", "obs_x264"), whole(v, "w") & ~1, whole(v, "h") & ~1, std::max(1, whole(v, "divide", 1)), object(v, "ajustes"));
	uint32_t tracks = std::max(1u, uint32_t(num(a, "pistas", 1)));
	for (int t = 0; t < TRACKS; t++)
		if (tracks & 1u << t) {
			o->audio.push_back(audio_encoder(text(a, "tipo", "ffmpeg_aac"), t, whole(a, "bitrate", 160)));
			if (kind != "archivo")
				break;
		}
	o->say("conectando");
	Str why;
	if (!o->begin(why))
		throw Problem{why};
	if (!o->done)
		outs[id] = o;
}
void stop_output(const Str &id, bool now)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	if (auto o = outs.find(id); o != outs.end())
		o->second->stop(now);
}
void stop_all()
{
	{
		std::lock_guard<std::recursive_mutex> l(lock);
		for (auto &[_, o] : outs)
			o->stop(false);
	}
	for (int i = 0; i < 100 && any_output(); i++)
		sleep_ms(100);
	std::lock_guard<std::recursive_mutex> l(lock);
	for (auto &[_, o] : outs)
		o->stop(true);
	outs.clear();
}
void pause_output(const Str &id, bool on)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	auto o = outs.find(id);
	if (o == outs.end() || !std::dynamic_pointer_cast<Recorder>(o->second))
		throw Problem{"Esa salida no se puede pausar."};
	o->second->pause(on);
}
void split_output(const Str &id)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	if (auto o = outs.find(id); o != outs.end())
		o->second->cut();
}
void save_replay()
{
	std::lock_guard<std::recursive_mutex> l(lock);
	bool any = false;
	for (auto &[_, o] : outs)
		if (auto r = std::dynamic_pointer_cast<Replay>(o))
			r->save(), any = true;
	if (!any)
		throw Problem{"Activa la repetición antes de guardarla."};
}
void output_stats(json &out)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	sweep();
	json all = json::array();
	uint64_t now = now_ns();
	for (auto &[id, o] : outs) {
		uint64_t b = o->bytes();
		double kbps = o->at && b >= o->last ? double(b - o->last) * 8e6 / double(now - o->at) : 0;
		o->last = b, o->at = now;
		json d = {{"salida", id}, {"kbps", int64_t(kbps)}, {"bytes", b}, {"cuadros", o->frames()}, {"perdidos", 0}, {"congestion", 0}, {"conexion_ms", 0}};
		o->stats(d);
		all.push_back(d);
	}
	out["salidas"] = all;
	sender_stats(out);
}
