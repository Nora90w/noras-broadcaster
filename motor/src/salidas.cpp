// Transmisiones, grabaciones y repetición. Las salidas iguales comparten un solo codificador.
#include "envio.h"
#include "motor.h"
#include <algorithm>
#include <atomic>

struct Out {
	Str id, canvas, path;
	bool live = false;
	OBSServiceAutoRelease service;
	OBSEncoderAutoRelease video;
	std::vector<OBSEncoderAutoRelease> audio;
	OBSOutputAutoRelease output;
	uint64_t bytes = 0, at = 0;
	// Retraso pedido, y cuándo empezó y cuándo se pidió terminar. Con retraso, lo grabado sale tarde.
	uint32_t delay = 0;
	bool paused = false;
	bool own = false; // sale por el envío propio y no por el de OBS
	uint64_t begun = 0;
	std::atomic<uint64_t> ending{0};
	std::atomic<bool> aired{false};
	std::atomic<bool> done{false};
};
/// Tope del retraso, en segundos. libobs guarda en la RAM lo que falta por salir, una copia por destino.
static constexpr double MAX_DELAY = 300;
static std::recursive_mutex lock;
static std::map<Str, std::unique_ptr<Out>> outs;
static std::map<Str, OBSWeakEncoderAutoRelease> encoders;

static void sweep()
{
	for (auto it = outs.begin(); it != outs.end();)
		it = it->second->done && !obs_output_active(it->second->output) ? outs.erase(it) : std::next(it);
}
bool any_output()
{
	std::lock_guard<std::recursive_mutex> l(lock);
	sweep();
	return !outs.empty();
}

static void state(const Out *o, const char *name, const std::function<void(obs_data_t *)> &fill = {})
{
	event("salida", [&](obs_data_t *d) {
		obs_data_set_string(d, "salida", o->id.c_str());
		obs_data_set_string(d, "estado", name);
		if (!o->path.empty())
			obs_data_set_string(d, "archivo", o->path.c_str());
		if (fill)
			fill(d);
	});
}
static const char *reason(int code)
{
	switch (code) {
	case OBS_OUTPUT_SUCCESS: return "";
	case OBS_OUTPUT_BAD_PATH: return "La dirección del servidor o la carpeta no es válida.";
	case OBS_OUTPUT_CONNECT_FAILED: return "No pude conectar con el servidor.";
	case OBS_OUTPUT_INVALID_STREAM: return "El servidor rechazó la clave de transmisión.";
	case OBS_OUTPUT_DISCONNECTED: return "Se perdió la conexión.";
	case OBS_OUTPUT_UNSUPPORTED: return "Ese formato no admite el códec o el sonido elegido.";
	case OBS_OUTPUT_NO_SPACE: return "No queda espacio en el disco.";
	case OBS_OUTPUT_ENCODE_ERROR: return "Falló el codificador de video.";
	case OBS_OUTPUT_HDR_DISABLED: return "El servidor no acepta HDR.";
	default: return "La salida se detuvo por un error.";
	}
}

static void on_start(void *p, calldata_t *)
{
	auto *o = static_cast<Out *>(p);
	o->aired = true;
	// Si ya se pidió terminar, el comienzo sale igual, pero sigue cerrando.
	state(o, o->ending ? "deteniendo" : "activa");
}
static void on_stopping(void *p, calldata_t *) { state(static_cast<Out *>(p), "deteniendo"); }
static void on_reconnect(void *p, calldata_t *) { state(static_cast<Out *>(p), "reconectando"); }
static void on_back(void *p, calldata_t *) { state(static_cast<Out *>(p), "activa"); }
static void on_saved(void *p, calldata_t *)
{
	auto *o = static_cast<Out *>(p);
	calldata_t c = {};
	proc_handler_call(obs_output_get_proc_handler(o->output), "get_last_replay", &c);
	const char *path = calldata_string(&c, "path");
	event("repeticion", [&](obs_data_t *d) { obs_data_set_string(d, "archivo", path ? path : ""); });
	calldata_free(&c);
}
static void finish(Out *o, int code)
{
	const char *last = obs_output_get_last_error(o->output);
	Str detail = last ? last : "";
	state(o, "detenida", [&](obs_data_t *d) {
		obs_data_set_string(d, "error", reason(code));
		obs_data_set_string(d, "detalle", code ? detail.c_str() : "");
	});
	o->done = true;
}
static void on_stop(void *p, calldata_t *c)
{
	finish(static_cast<Out *>(p), (int)calldata_int(c, "code"));
}
/// Avisos del envío propio. Su salida de libobs termina al dejar de capturar, y ahí todavía falta enviar.
static void on_sending(void *p, calldata_t *c)
{
	auto *o = static_cast<Out *>(p);
	switch (Sending(calldata_int(c, "estado"))) {
	case Sending::live: on_start(p, c); break;
	case Sending::lost: state(o, "reconectando"); break;
	case Sending::ended: finish(o, (int)calldata_int(c, "code"));
	}
}

/// Un codificador ya abierto con las mismas opciones, o uno nuevo.
static OBSEncoderAutoRelease encoder(const Str &key, const std::function<obs_encoder_t *()> &make)
{
	if (OBSEncoderAutoRelease e = obs_weak_encoder_get_encoder(encoders[key]); e)
		return e;
	OBSEncoderAutoRelease e = make();
	if (!e)
		throw Problem{"Ese codificador no está disponible en este equipo."};
	encoders[key] = obs_encoder_get_weak_encoder(e);
	return e;
}

void start_output(obs_data_t *in)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	sweep();
	Str id = text(in, "salida"), url = text(in, "url"), path = text(in, "archivo"), kind = text(in, "clase", "directo");
	if (outs.count(id))
		throw Problem{"Esa salida ya está en marcha."};
	Canvas &c = canvas_of(text(in, "lienzo"));
	if (world.idle)
		set_idle(false);
	video_t *video = c.main ? obs_get_video() : obs_canvas_get_video(c.canvas);

	auto o = std::make_unique<Out>();
	o->id = id, o->canvas = c.id, o->path = path;
	o->live = kind == "directo";

	// Video: mismo lienzo, codificador, tamaño y opciones = la misma compresión.
	OBSDataAutoRelease v = object(in, "video"), vs = object(v, "ajustes");
	Str ve = text(v, "tipo", "obs_x264");
	uint32_t w = (uint32_t)num(v, "w") & ~1u, h = (uint32_t)num(v, "h") & ~1u, part = (uint32_t)std::max(1.0, num(v, "divide", 1));
	OBSServiceAutoRelease service;
	bool rtmp = url.rfind("rtmp", 0) == 0;
	Str key = c.id + "|" + ve + "|" + std::to_string(w) + "x" + std::to_string(h) + "/" + std::to_string(part) + json(vs);
	o->video = encoder(key, [&] {
		obs_encoder_t *e = obs_video_encoder_create(ve.c_str(), key.c_str(), vs, nullptr);
		if (e) {
			obs_encoder_set_video(e, video);
			if (w && h && (w != c.width || h != c.height)) {
				obs_encoder_set_scaled_size(e, w, h);
				obs_encoder_set_gpu_scale_type(e, OBS_SCALE_BICUBIC);
			}
			if (part > 1)
				obs_encoder_set_frame_rate_divisor(e, part);
		}
		return e;
	});

	// Sonido: una pista por cada bit elegido. Los directos llevan una sola.
	OBSDataAutoRelease a = object(in, "sonido"), as = obs_data_create();
	Str ae = text(a, "tipo", "ffmpeg_aac");
	obs_data_set_int(as, "bitrate", (int)num(a, "bitrate", 160));
	uint32_t tracks = std::max(1u, (uint32_t)num(a, "pistas", 1));
	for (size_t t = 0; t < MAX_AUDIO_MIXES; t++) {
		if (!(tracks & (1u << t)))
			continue;
		Str name = ae + "|" + std::to_string(t) + json(as);
		o->audio.push_back(encoder(name, [&] {
			obs_encoder_t *e = obs_audio_encoder_create(ae.c_str(), name.c_str(), as, t, nullptr);
			if (e)
				obs_encoder_set_audio(e, obs_get_audio());
			return e;
		}));
		if (o->live)
			break;
	}

	OBSDataAutoRelease s = obs_data_create();
	Str type;
	if (kind == "directo") {
		o->delay = (uint32_t)std::clamp(num(in, "retraso"), 0.0, MAX_DELAY);
		o->own = rtmp && text(in, "envio") == "propio" && sender_available();
		type = o->own ? "nora_envio" : rtmp ? "rtmp_output" : "ffmpeg_mpegts_muxer";
		if (o->own) {
			obs_data_set_string(s, "url", url.c_str());
			obs_data_set_string(s, "clave", text(in, "clave").c_str());
			obs_data_set_int(s, "retraso", o->delay);
			obs_data_set_int(s, "reintentos", (int)num(in, "reintentos", 100));
			obs_data_set_int(s, "espera", (int)num(in, "espera", 3));
		}
		OBSDataAutoRelease sv = obs_data_create();
		obs_data_set_string(sv, "server", url.c_str());
		obs_data_set_string(sv, "key", text(in, "clave").c_str());
		o->service = obs_service_create_private("nora_servicio", id.c_str(), sv);
	} else if (kind == "repeticion") {
		type = "replay_buffer";
		obs_data_set_string(s, "directory", text(in, "carpeta").c_str());
		obs_data_set_string(s, "format", "Repeticion %CCYY-%MM-%DD %hh-%mm-%ss");
		obs_data_set_string(s, "extension", text(in, "formato", "mp4").c_str());
		obs_data_set_int(s, "max_time_sec", (int)num(in, "segundos", 30));
		obs_data_set_int(s, "max_size_mb", (int)num(in, "mb", 512));
	} else {
		Str ext = path.substr(path.find_last_of('.') + 1);
		// Estos dos se pueden abrir aunque la app se cierre de golpe.
		type = ext == "mp4" ? "mp4_output" : ext == "mov" ? "mov_output" : ext == "flv" ? "flv_output" : "ffmpeg_muxer";
		obs_data_set_string(s, "path", path.c_str());
		if (double min = num(in, "cortar_min"); min > 0) {
			obs_data_set_bool(s, "split_file", true);
			obs_data_set_int(s, "max_time_sec", (int)(min * 60));
			obs_data_set_string(s, "directory", path.substr(0, path.find_last_of('/')).c_str());
			obs_data_set_string(s, "extension", ext.c_str());
			obs_data_set_string(s, "format", "Nora %CCYY-%MM-%DD %hh-%mm-%ss");
		}
	}
	o->output = obs_output_create(type.c_str(), id.c_str(), s, nullptr);
	if (!o->output)
		throw Problem{"Esa salida no está disponible en este equipo."};
	Out *p = o.get();
	obs_output_set_video_encoder(p->output, p->video);
	for (size_t i = 0; i < p->audio.size(); i++)
		obs_output_set_audio_encoder(p->output, p->audio[i], i);
	if (p->service && !p->own) {
		obs_output_set_service(p->output, p->service);
		obs_output_set_reconnect_settings(p->output, (int)num(in, "reintentos", 100), (int)num(in, "espera", 3));
		// Sin OBS_OUTPUT_DELAY_PRESERVE: tras un corte, el retraso queda igual y se pierde lo que ya venció.
		obs_output_set_delay(p->output, p->delay, 0);
	}
	signal_handler_t *sh = obs_output_get_signal_handler(p->output);
	if (p->own) {
		signal_handler_connect(sh, "nora_envio", on_sending, p);
	} else {
		signal_handler_connect(sh, "start", on_start, p);
		signal_handler_connect(sh, "stop", on_stop, p);
	}
	signal_handler_connect(sh, "stopping", on_stopping, p);
	signal_handler_connect(sh, "reconnect", on_reconnect, p);
	signal_handler_connect(sh, "reconnect_success", on_back, p);
	if (kind == "repeticion")
		signal_handler_connect(sh, "saved", on_saved, p);
	outs[id] = std::move(o);
	p->begun = os_gettime_ns();
	state(p, "conectando");
	if (!obs_output_start(p->output)) {
		const char *e = obs_output_get_last_error(p->output);
		Str why = e && *e ? e : "No pude iniciar esa salida.";
		outs.erase(id);
		throw Problem{why};
	}
}

static void cut(Out &o)
{
	if (o.own) {
		sender_cut(o.output);
		obs_output_stop(o.output);
	} else
		obs_output_force_stop(o.output);
}
void stop_output(const Str &id, bool now)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	auto o = outs.find(id);
	if (o == outs.end())
		return;
	// «Ya» descarta lo que el retraso todavía guarda; si no, sale completo antes de cerrar.
	if (now)
		cut(*o->second);
	else if (!o->second->ending.exchange(os_gettime_ns()))
		obs_output_stop(o->second->output);
}
void stop_all()
{
	{
		std::lock_guard<std::recursive_mutex> l(lock);
		for (auto &[_, o] : outs)
			obs_output_stop(o->output);
	}
	for (int i = 0; i < 100 && any_output(); i++)
		os_sleep_ms(100);
	std::lock_guard<std::recursive_mutex> l(lock);
	for (auto &[_, o] : outs)
		cut(*o);
	outs.clear();
	encoders.clear();
}
/// En libobs la pausa vive en el codificador, y las grabaciones con las mismas opciones comparten uno: pausar la segunda falla.
/// Por eso se pausa una sola de cada grupo, y las demás la siguen.
void pause_output(const Str &id, bool on)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	auto it = outs.find(id);
	if (it == outs.end() || it->second->live)
		throw Problem{"Esa salida no se puede pausar."};
	Out &o = *it->second;
	if (o.paused == on)
		return;
	std::vector<Out *> group;
	for (auto &[_, x] : outs)
		if (!x->live && !x->done && x->video == o.video)
			group.push_back(x.get());
	bool held = false; // ya hay una pausada de verdad
	for (Out *x : group)
		held |= obs_output_paused(x->output);
	if (held != on) {
		bool ok = false;
		for (Out *x : group)
			ok |= on ? !ok && obs_output_can_pause(x->output) && obs_output_pause(x->output, true) : obs_output_paused(x->output) && obs_output_pause(x->output, false);
		if (!ok)
			throw Problem{"Esa salida no se puede pausar."};
	}
	for (Out *x : group)
		x->paused = on, state(x, on ? "pausada" : "activa");
}
static void call(Out &o, const char *what)
{
	calldata_t c = {};
	proc_handler_call(obs_output_get_proc_handler(o.output), what, &c);
	calldata_free(&c);
}
void split_output(const Str &id)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	if (auto o = outs.find(id); o != outs.end())
		call(*o->second, "split_file");
}
void save_replay()
{
	std::lock_guard<std::recursive_mutex> l(lock);
	bool any = false;
	for (auto &[_, o] : outs)
		if (Str(obs_output_get_id(o->output)) == "replay_buffer") {
			call(*o, "save");
			any = true;
		}
	if (!any)
		throw Problem{"Activa la repetición antes de guardarla."};
}

void output_stats(obs_data_t *out)
{
	std::lock_guard<std::recursive_mutex> l(lock);
	sweep();
	OBSDataArrayAutoRelease a = obs_data_array_create();
	uint64_t now = os_gettime_ns();
	for (auto &[id, o] : outs) {
		OBSDataAutoRelease d = obs_data_create();
		uint64_t bytes = obs_output_get_total_bytes(o->output);
		double kbps = o->at && bytes >= o->bytes ? (bytes - o->bytes) * 8e6 / double(now - o->at) : 0;
		o->bytes = bytes, o->at = now;
		obs_data_set_string(d, "salida", id.c_str());
		obs_data_set_int(d, "kbps", (long long)kbps);
		obs_data_set_int(d, "bytes", (long long)bytes);
		obs_data_set_int(d, "cuadros", obs_output_get_total_frames(o->output));
		obs_data_set_int(d, "perdidos", obs_output_get_frames_dropped(o->output));
		obs_data_set_double(d, "congestion", obs_output_get_congestion(o->output));
		obs_data_set_int(d, "conexion_ms", obs_output_get_connect_time_ms(o->output));
		if (o->delay) {
			obs_data_set_int(d, "retraso", o->own ? o->delay : obs_output_get_active_delay(o->output));
			// Segundos hasta que salga el primer cuadro, o hasta que termine de salir el último.
			uint64_t from = o->ending ? o->ending.load() : o->aired ? 0 : o->begun;
			if (from)
				obs_data_set_int(d, "faltan", std::max<long long>(0, o->delay - (long long)((now - from) / 1000000000)));
		}
		obs_data_array_push_back(a, d);
	}
	obs_data_set_array(out, "salidas", a);
	sender_stats(out);
}

// Servicio propio, solo dirección y clave. El módulo rtmp-services de OBS además
// descarga listas de obsproject.com al abrirse, y aquí nada sale sin que se pida.
struct Service {
	Str url, key, user, pass, protocol;
};
void register_service()
{
	static obs_service_info i = {};
	i.id = "nora_servicio";
	i.get_name = [](void *) { return "Destino"; };
	i.update = [](void *p, obs_data_t *s) {
		auto *v = static_cast<Service *>(p);
		v->url = text(s, "server"), v->key = text(s, "key"), v->user = text(s, "username"), v->pass = text(s, "password");
		Str scheme = v->url.substr(0, v->url.find("://"));
		v->protocol = scheme == "rtmps" ? "RTMPS" : scheme == "srt" ? "SRT" : scheme == "rist" ? "RIST" : "RTMP";
	};
	i.create = [](obs_data_t *s, obs_service_t *) -> void * {
		auto *v = new Service;
		i.update(v, s);
		return v;
	};
	i.destroy = [](void *p) { delete static_cast<Service *>(p); };
	i.get_url = [](void *p) { return static_cast<Service *>(p)->url.c_str(); };
	i.get_key = [](void *p) { return static_cast<Service *>(p)->key.c_str(); };
	i.get_username = [](void *p) { return static_cast<Service *>(p)->user.c_str(); };
	i.get_password = [](void *p) { return static_cast<Service *>(p)->pass.c_str(); };
	i.get_protocol = [](void *p) { return static_cast<Service *>(p)->protocol.c_str(); };
	i.get_connect_info = [](void *p, uint32_t type) -> const char * {
		auto *v = static_cast<Service *>(p);
		switch (type) {
		case OBS_SERVICE_CONNECT_INFO_SERVER_URL: return v->url.c_str();
		case OBS_SERVICE_CONNECT_INFO_STREAM_KEY: return v->key.c_str();
		case OBS_SERVICE_CONNECT_INFO_USERNAME: return v->user.empty() ? nullptr : v->user.c_str();
		case OBS_SERVICE_CONNECT_INFO_PASSWORD: return v->pass.empty() ? nullptr : v->pass.c_str();
		case OBS_SERVICE_CONNECT_INFO_ENCRYPT_PASSPHRASE: return v->pass.empty() ? nullptr : v->pass.c_str();
		}
		return nullptr;
	};
	i.can_try_to_connect = [](void *p) { return !static_cast<Service *>(p)->url.empty(); };
	obs_register_service(&i);
}
