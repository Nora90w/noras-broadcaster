// Recibe órdenes JSON, una por línea, y responde por la salida estándar. Las mismas que `nora-motor`.
#include "nucleo.h"
#include <algorithm>
#include <filesystem>
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>
#include <timeapi.h>
#else
#include "x11.h"
#endif
extern "C" {
#include <libavdevice/avdevice.h>
#include <libavutil/log.h>
}

#ifdef _WIN32
// En equipos con dos tarjetas, el controlador le da al motor la de más potencia. Lo que la persona elija en Windows manda.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

static std::atomic<bool> running{true}, meters{false}, rest{false};

static void order(const Str &what, const json &in, json &out)
{
	if (what == "estado")
		apply_state(object(in, "estado"));
	else if (what == "escena")
		show_scene(text(in, "lienzo"), text(in, "escena"), whole(in, "ms", 300));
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
		watch_previews();
	} else if (what == "monitor")
		set_monitor(text(in, "nombre", "Default"), text(in, "dispositivo", "default"));
	else
		throw Problem{"Orden desconocida: " + what};
}

/// Medidores, tamaños de las fuentes y estadísticas. Solo escribe si hay algo nuevo.
static void pulse()
{
	name_thread("nora-pulso");
	std::set<Str> silent;
	uint64_t drawn = 0, at = now_ns();
	bool seen = true;
	for (int n = 0; running; n++) {
		sleep_ms(66);
		if (n % 7 == 0)
			seen = watch_previews();
		if (meters && seen) {
			json d = json::object();
			read_meters([&](const Str &id, float p) {
				// El silencio se avisa una sola vez.
				bool quiet = !(p > -90);
				if (quiet && silent.count(id))
					return;
				quiet ? (void)silent.insert(id) : (void)silent.erase(id);
				d[id] = quiet ? -100 : p;
			});
			if (!d.empty())
				event("medidores", {{"db", d}});
		}
		if (n % 8 == 0) {
			json d = json::object();
			std::lock_guard<std::recursive_mutex> l(world.lock);
			auto tell = [&](const Str &id, Used &u) {
				if (!u.source || (u.source->w == u.w && u.source->h == u.h))
					return;
				u.w = u.source->w, u.h = u.source->h;
				d[id] = {{"w", u.w}, {"h", u.h}};
				for (auto &[other, first] : world.same)
					if (first == id)
						d[other] = d[id];
			};
			for (auto &[id, u] : world.sources)
				tell(id, u);
			if (!d.empty())
				event("tamanos", {{"de", d}});
		}
		if (n % 15 == 0) {
			uint64_t now = now_ns(), total = previews_drawn;
			json d = {{"cpu", cpu_percent()}, {"ram", ram_mb()}, {"fps", pace.fps.load()}, {"ms", pace.ms.load()}, {"previa", double(total - drawn) * 1e9 / double(now - at)}, {"cuadros", pace.frames.load()},
				{"atrasados", pace.late.load()}, {"saltados", pace.skipped.load()}, {"hoja_mb", sheet_copied() / 1000000}};
			drawn = total, at = now;
			output_stats(d);
			event("datos", d);
		}
	}
}

int main(int argc, char **argv)
{
	open_wire();
#ifdef _WIN32
	static_cast<void>(argc);
	static_cast<void>(argv);
	// El CRT entrega argv en la página ANSI de Windows. La ruta de AppData puede tener tildes:
	// léela de la línea de comandos UTF-16 y conviértela a UTF-8 antes de construir filesystem::path.
	int wide_argc = 0;
	LPWSTR *wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc);
	if (!wide_argv || wide_argc <= 2) {
		if (wide_argv) LocalFree(wide_argv);
		event("fallo", {{"texto", "No pude leer la carpeta temporal del motor."}});
		return 2;
	}
	int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[2], -1, nullptr, 0, nullptr, nullptr);
	if (bytes <= 1) {
		LocalFree(wide_argv);
		event("fallo", {{"texto", "La ruta temporal del motor no es válida."}});
		return 2;
	}
	Str path(static_cast<size_t>(bytes), '\\0');
	if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[2], -1, path.data(), bytes, nullptr, nullptr)) {
		LocalFree(wide_argv);
		event("fallo", {{"texto", "No pude convertir la ruta temporal del motor."}});
		return 2;
	}
	path.resize(static_cast<size_t>(bytes - 1));
	temp_folder = path;
	LocalFree(wide_argv);
#else
	temp_folder = argc > 2 ? argv[2] : ".";
#endif
	std::error_code e;
	std::filesystem::create_directories(std::filesystem::path(std::u8string(temp_folder.begin(), temp_folder.end())), e);
#ifdef _WIN32
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	SetErrorMode(SEM_FAILCRITICALERRORS);
	// Si el motor se cierra de golpe, el registro dice dónde.
	SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *e) -> LONG {
		HMODULE m = nullptr;
		char name[MAX_PATH] = "";
		void *at = e->ExceptionRecord->ExceptionAddress;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(at), &m);
		GetModuleFileNameA(m, name, sizeof name);
		note(Level::error, "Cierre inesperado 0x%08lx en %s+0x%llx (motor en %p)", e->ExceptionRecord->ExceptionCode, name, static_cast<unsigned long long>(static_cast<char *>(at) - reinterpret_cast<char *>(m)), static_cast<void *>(GetModuleHandleA(nullptr)));
		// Los que llamaron, de adentro hacia afuera, para encontrar la línea.
		void *trace[25];
		HMODULE me = GetModuleHandleA(nullptr);
		int n = CaptureStackBackTrace(0, 24, trace, nullptr);
		trace[n++] = m ? at : *reinterpret_cast<void **>(e->ContextRecord->Rsp); // saltó a la nada: quien llamó está en la pila
		for (int i = 0; i < n; i++)
			if (static_cast<char *>(trace[i]) > reinterpret_cast<char *>(me) && static_cast<char *>(trace[i]) < reinterpret_cast<char *>(me) + 0x2000000)
				note(Level::error, "  +0x%llx", static_cast<unsigned long long>(static_cast<char *>(trace[i]) - reinterpret_cast<char *>(me)));
		return EXCEPTION_EXECUTE_HANDLER;
	});
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	timeBeginPeriod(1);
#else
	XInitThreads();
	if (!x_display()) {
		event("fallo", {{"texto", "No encontré la pantalla. El motor necesita X11 o XWayland."}});
		return 2;
	}
#endif
	avdevice_register_all();
	av_log_set_callback([](void *who, int level, const char *f, va_list a) {
		if (level > AV_LOG_ERROR || level > av_log_get_level())
			return;
		char s[1024];
		int prefix = 0;
		av_log_format_line2(who, level, f, a, s, sizeof s, &prefix);
		note(Level::warning, "%s", s);
	});
	Str why;
	if (!open_gpu(why)) {
		event("fallo", {{"texto", why}});
		return 2;
	}
	note(Level::info, "Motor de Nora. Tarjeta: %s", gpu().name().c_str());
	std::thread windows(run_windows), beat(pulse), video(run_video), audio(run_audio);
	event("listo");

	Str line;
	while (std::getline(std::cin, line)) {
		json in = json::parse(line, nullptr, false);
		if (!in.is_object())
			continue;
		json out = {{"id", in.value("id", json(0))}};
		Str what = text(in, "orden");
		if (what == "salir")
			break;
		try {
			// Abrir una salida y buscar codificadores puede tardar: el video no espera.
			if (what == "tipos")
				order(what, in, out);
			else {
				std::lock_guard<std::recursive_mutex> l(world.lock);
				order(what, in, out);
			}
		} catch (const Problem &p) {
			out["error"] = p.text;
		} catch (const std::exception &x) {
			out["error"] = Str("El motor no entendió la orden: ") + x.what();
		}
		emit(out);
	}
	// Al cerrar la app o su tubería, los archivos quedan bien terminados.
	stop_all();
	running = false;
	beat.join();
	stop_video();
	video.join();
	drop_views();
	stop_windows();
	windows.join();
	stop_audio();
	audio.join();
	{
		std::lock_guard<std::recursive_mutex> l(world.lock);
		world.scenes.clear(), world.canvases.clear(), world.sources.clear();
	}
	close_gpu();
	_Exit(0);
}
