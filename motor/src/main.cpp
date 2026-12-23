#include "envio.h"
#include "motor.h"
#include <util/config-file.h>
#include <util/profiler.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <iostream>
#include <iterator>
#include <thread>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <obs-nix-platform.h>
#endif

#ifdef _WIN32
// En equipos con dos tarjetas, el controlador le da al motor la de más potencia, sea NVIDIA o AMD. OBS hace lo mismo.
// Lo que la persona elija en Configuración de Windows, Gráficos, manda sobre esto.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

static std::mutex out_lock;
static std::atomic<bool> running{true};
static std::atomic<bool> meters{false};
/// La app pide reposo: está minimizada o sin ventana.
static std::atomic<bool> rest{false};
static bool verbose = getenv("NORA_DEBUG") != nullptr;

Str json(obs_data_t *d)
{
	const char *s = obs_data_get_json(d);
	return s ? s : "{}";
}
void each(obs_data_t *d, const char *list, const std::function<void(obs_data_t *)> &f)
{
	OBSDataArrayAutoRelease a = obs_data_get_array(d, list);
	for (size_t i = 0, n = obs_data_array_count(a); i < n; i++) {
		OBSDataAutoRelease o = obs_data_array_item(a, i);
		f(o);
	}
}
void emit(obs_data_t *d)
{
	Str s = json(d) + "\n";
	std::lock_guard<std::mutex> l(out_lock);
	fwrite(s.data(), 1, s.size(), stdout);
	fflush(stdout);
}
void event(const char *name, const std::function<void(obs_data_t *)> &fill)
{
	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_string(d, "ev", name);
	if (fill)
		fill(d);
	emit(d);
}

static void logger(int level, const char *format, va_list args, void *)
{
	if (level > LOG_INFO)
		return;
	char line[4096];
	vsnprintf(line, sizeof line, format, args);
	// De lo informativo solo queda qué tarjeta se usa y si la compresión tuvo que pasar por el procesador.
	static const char *KEEP[] = {"on adapter", "OpenGL loaded successfully", "to non-texture encoder"};
	if (level > LOG_WARNING && !verbose && std::none_of(std::begin(KEEP), std::end(KEEP), [&](const char *k) { return strstr(line, k); }))
		return;
	event("registro", [&](obs_data_t *d) {
		obs_data_set_int(d, "nivel", level);
		obs_data_set_string(d, "texto", line);
	});
}

/// Carga un módulo de libobs si está y sirve en este equipo.
static bool load(const Str &root, const char *name)
{
#ifdef _WIN32
	Str bin = root + "/core/" + name + "/" + name + ".dll", data = root + "/core/" + name + "/data";
#else
	Str bin = root + "/lib/obs-modules/core/" + name + ".so", data = root + "/share/obs/obs-modules/core/" + name;
	if (!os_file_exists(data.c_str()))
		data = root + "/share/obs/obs-plugins/" + name;
#endif
	if (!os_file_exists(bin.c_str()))
		return false;
	obs_module_t *m = nullptr;
	return obs_open_module(&m, bin.c_str(), data.c_str()) == MODULE_SUCCESS && obs_init_module(m);
}

static const char *MODULES[] = {
	"obs-nvenc", "obs-qsv11", "obs-ffmpeg", "obs-x264", "obs-outputs", "obs-filters", "obs-transitions", "image-source", "text-freetype2",
#ifdef _WIN32
	"win-capture", "win-dshow", "win-wasapi", "obs-text",
#else
	"linux-capture", "linux-pipewire", "linux-pulseaudio", "linux-alsa", "linux-v4l2",
#endif
};

static void order(const Str &what, obs_data_t *in, obs_data_t *out)
{
	if (what == "estado")
		apply_state(object(in, "estado"));
	else if (what == "escena")
		show_scene(text(in, "lienzo"), text(in, "escena"), (int)num(in, "ms", 300));
	else if (what == "tipos")
		describe_kinds(out);
	else if (what == "opciones")
		describe_properties(in, out);
	else if (what == "boton")
		press_button(in, out);
	else if (what == "iniciar")
		start_output(in);
	else if (what == "detener")
		stop_output(text(in, "salida"), flag(in, "ya"));
	else if (what == "pausar")
		pause_output(text(in, "salida"), flag(in, "si", true));
	else if (what == "cortar")
		split_output(text(in, "salida"));
	else if (what == "repeticion")
		save_replay();
	else if (what == "vista")
		set_view(in);
	else if (what == "foto")
		screenshot(in);
	else if (what == "hoja")
		set_sheet(in);
	else if (what == "medidores")
		meters = flag(in, "si");
	else if (what == "reposo") {
		rest = flag(in, "si");
		// Al volver no espera a la próxima revisión.
		watch_previews();
	} else if (what == "monitor") {
		if (!obs_set_audio_monitoring_device(text(in, "nombre", "Default").c_str(), text(in, "dispositivo", "default").c_str()))
			throw Problem{"No pude usar ese dispositivo para escuchar."};
	} else
		throw Problem{"Orden desconocida: " + what};
}

/// Medidores, tamaños de las fuentes y estadísticas. Solo escribe si hay algo nuevo.
static void pulse()
{
	// Cambiar de ventana un rato no cuenta: entrar y salir del reposo reinicia el video y se nota.
	const char *rest_after = getenv("NORA_REPOSO");
	const uint64_t patience = (uint64_t)((rest_after ? atof(rest_after) : 300.0) * 1e9);
	uint64_t seen_at = os_gettime_ns();
	os_cpu_usage_info_t *cpu = os_cpu_usage_info_start();
	std::set<Str> silent;
	uint64_t drawn = 0, at = os_gettime_ns();
	for (int n = 0; running; n++) {
		os_sleep_ms(66);
		if (n % 7 == 0) {
			// Sin nadie mirando y sin nada en marcha durante varios minutos, el motor casi se duerme.
			std::lock_guard<std::recursive_mutex> l(world.lock);
			if ((watch_previews() && !rest) || any_output())
				seen_at = os_gettime_ns();
			set_idle(os_gettime_ns() - seen_at > patience);
		}
		if (meters && previews_seen()) {
			OBSDataAutoRelease d = obs_data_create();
			bool any = false;
			std::lock_guard<std::recursive_mutex> l(world.lock);
			for (auto &[id, s] : world.sources) {
				if (!s.meter)
					continue;
				float p;
				{
					std::lock_guard<std::mutex> m(s.meter->lock);
					p = s.meter->peak;
					s.meter->peak = -INFINITY;
				}
				// El silencio se avisa una sola vez.
				bool quiet = !(p > -90);
				if (quiet && silent.count(id))
					continue;
				quiet ? (void)silent.insert(id) : (void)silent.erase(id);
				obs_data_set_double(d, id.c_str(), quiet ? -100 : p);
				any = true;
			}
			if (any)
				event("medidores", [&](obs_data_t *e) { obs_data_set_obj(e, "db", d); });
		}
		if (n % 8 == 0) {
			std::lock_guard<std::recursive_mutex> l(world.lock);
			OBSDataAutoRelease d = obs_data_create();
			bool any = false;
			for (auto &[id, s] : world.sources) {
				uint32_t w = obs_source_get_width(s.source), h = obs_source_get_height(s.source);
				if (w == s.width && h == s.height)
					continue;
				s.width = w, s.height = h;
				OBSDataAutoRelease z = obs_data_create();
				obs_data_set_int(z, "w", w);
				obs_data_set_int(z, "h", h);
				obs_data_set_obj(d, id.c_str(), z);
				any = true;
			}
			if (any)
				event("tamanos", [&](obs_data_t *e) { obs_data_set_obj(e, "de", d); });
		}
		if (n % 15 == 0)
			event("datos", [&](obs_data_t *d) {
				obs_data_set_double(d, "cpu", os_cpu_usage_info_query(cpu));
				obs_data_set_double(d, "ram", os_get_proc_resident_size() / 1048576.0);
				obs_data_set_double(d, "fps", obs_get_active_fps());
				obs_data_set_double(d, "ms", obs_get_average_frame_time_ns() / 1e6);
				uint64_t now = os_gettime_ns(), total = previews_drawn;
				obs_data_set_double(d, "previa", (total - drawn) * 1e9 / (now - at));
				drawn = total, at = now;
				obs_data_set_int(d, "cuadros", obs_get_total_frames());
				obs_data_set_int(d, "atrasados", obs_get_lagged_frames());
				video_t *v = obs_get_video();
				obs_data_set_int(d, "saltados", v ? video_output_get_skipped_frames(v) : 0);
				obs_data_set_int(d, "hoja_mb", (long long)(sheet_copied() / 1000000));
				output_stats(d);
			});
	}
	os_cpu_usage_info_destroy(cpu);
}

int main(int argc, char **argv)
{
	Str root = argc > 1 ? argv[1] : "", config = argc > 2 ? argv[2] : ".", locale = argc > 3 ? argv[3] : "es-ES";
#ifdef _WIN32
	_setmode(_fileno(stdout), _O_BINARY);
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	SetErrorMode(SEM_FAILCRITICALERRORS);
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	// El módulo oficial de captura consulta obsproject.com cada vez que se abre, y no trae cómo apagarlo.
	// Aquí nada sale sin que se pida: su consulta va a una dirección muerta. Los directos no usan curl.
	SetEnvironmentVariableW(L"https_proxy", L"http://127.0.0.1:9");
	const char *graphics = "libobs-d3d11";
#else
	XInitThreads();
	obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
	obs_set_nix_platform_display(XOpenDisplay(nullptr));
	const char *graphics = "libobs-opengl";
#endif
	base_set_log_handler(logger, nullptr);
	os_mkdirs(config.c_str());
	for (const char *m : MODULES)
		os_mkdirs((config + "/" + m).c_str());
	if (!obs_startup(locale.c_str(), config.c_str(), nullptr)) {
		event("fallo", [](obs_data_t *d) { obs_data_set_string(d, "texto", "No pude iniciar el motor."); });
		return 1;
	}
	obs_audio_info2 audio = {};
	audio.samples_per_sec = 48000;
	audio.speakers = SPEAKERS_STEREO;
	audio.max_buffering_ms = 960;
	obs_reset_audio2(&audio);
	obs_video_info v = {};
	v.graphics_module = graphics;
	v.fps_num = 60, v.fps_den = 1;
	v.base_width = v.output_width = 1920;
	v.base_height = v.output_height = 1080;
	v.output_format = VIDEO_FORMAT_NV12;
	v.gpu_conversion = true;
	v.colorspace = VIDEO_CS_709;
	v.range = VIDEO_RANGE_PARTIAL;
	v.scale_type = OBS_SCALE_BICUBIC;
	int r = obs_reset_video(&v);
	if (r != OBS_VIDEO_SUCCESS) {
		event("fallo", [&](obs_data_t *d) {
			obs_data_set_string(d, "texto", r == OBS_VIDEO_NOT_SUPPORTED ? "Tu tarjeta gráfica no es compatible con el motor." : "No pude iniciar la tarjeta gráfica.");
		});
		return 2;
	}
	OBSDataAutoRelease loaded = obs_data_create();
	for (const char *m : MODULES)
		obs_data_set_bool(loaded, m, load(root, m));
	obs_post_load_modules();
	start_previews();
	register_web();
	register_service();
	register_sender(config);
	std::thread windows(run_windows), beat(pulse);
	event("listo", [&](obs_data_t *d) {
		obs_data_set_string(d, "libobs", obs_get_version_string());
		obs_data_set_obj(d, "modulos", loaded);
	});

	Str line;
	while (std::getline(std::cin, line)) {
		OBSDataAutoRelease in = obs_data_create_from_json(line.c_str());
		if (!in)
			continue;
		OBSDataAutoRelease out = obs_data_create();
		obs_data_set_int(out, "id", obs_data_get_int(in, "id"));
		Str what = text(in, "orden");
		if (what == "salir")
			break;
		try {
			std::lock_guard<std::recursive_mutex> l(world.lock);
			order(what, in, out);
		} catch (const Problem &p) {
			obs_data_set_string(out, "error", p.text.c_str());
		}
		emit(out);
	}
	// Al cerrar la app o su tubería, los archivos quedan bien terminados.
	running = false;
	beat.join();
	stop_all();
	drop_views();
	stop_windows();
	windows.join();
	clear_world();
	drop_sheet();
	obs_shutdown();
	return 0;
}
