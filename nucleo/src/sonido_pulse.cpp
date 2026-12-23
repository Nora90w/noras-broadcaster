// Sonido en Linux por PulseAudio, que también atiende PipeWire. La biblioteca se carga al usarla: sin ella, la app abre igual.
#ifndef _WIN32
#include "sonido.h"
#include <algorithm>
#include <dlfcn.h>
#include <pulse/pulseaudio.h>
#include <pulse/simple.h>
namespace {
struct Pulse {
	void *a = dlopen("libpulse.so.0", RTLD_NOW), *b = dlopen("libpulse-simple.so.0", RTLD_NOW);
#define P(n) decltype(&::n) n = nullptr
	P(pa_simple_new); P(pa_simple_free); P(pa_simple_read); P(pa_simple_write); P(pa_simple_get_latency);
	P(pa_mainloop_new); P(pa_mainloop_free); P(pa_mainloop_get_api); P(pa_mainloop_iterate); P(pa_context_new); P(pa_context_connect); P(pa_context_get_state); P(pa_context_disconnect); P(pa_context_unref);
	P(pa_context_get_source_info_list); P(pa_context_get_sink_info_list); P(pa_operation_get_state); P(pa_operation_unref);
#undef P
	bool ok = false;
	Pulse()
	{
		if (!a || !b)
			return;
#define L(from, n) n = reinterpret_cast<decltype(n)>(dlsym(from, #n))
		L(b, pa_simple_new), L(b, pa_simple_free), L(b, pa_simple_read), L(b, pa_simple_write), L(b, pa_simple_get_latency);
		L(a, pa_mainloop_new), L(a, pa_mainloop_free), L(a, pa_mainloop_get_api), L(a, pa_mainloop_iterate), L(a, pa_context_new), L(a, pa_context_connect), L(a, pa_context_get_state), L(a, pa_context_disconnect), L(a, pa_context_unref);
		L(a, pa_context_get_source_info_list), L(a, pa_context_get_sink_info_list), L(a, pa_operation_get_state), L(a, pa_operation_unref);
#undef L
		ok = pa_simple_new && pa_mainloop_new && pa_context_get_source_info_list;
	}
};
Pulse &pulse()
{
	static Pulse p;
	return p;
}
/// `kind`: 0 micrófonos, 1 lo que suena en el equipo, 2 parlantes.
json devices(int kind)
{
	struct Found {
		json o = json::array();
		int kind;
	} found;
	found.kind = kind;
	Pulse &p = pulse();
	if (!p.ok)
		return found.o;
	pa_mainloop *m = p.pa_mainloop_new();
	pa_context *c = p.pa_context_new(p.pa_mainloop_get_api(m), "Nora's Broadcaster");
	uint64_t limit = now_ns() + SEC * 2;
	if (p.pa_context_connect(c, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) >= 0) {
		pa_context_state_t s;
		while ((s = p.pa_context_get_state(c)) != PA_CONTEXT_READY && PA_CONTEXT_IS_GOOD(s) && now_ns() < limit)
			if (p.pa_mainloop_iterate(m, 0, nullptr) == 0)
				sleep_ms(1);
		if (s == PA_CONTEXT_READY) {
			pa_operation *op = kind == 2 ? p.pa_context_get_sink_info_list(c, [](pa_context *, const pa_sink_info *i, int end, void *u) {
				if (!end)
					static_cast<Found *>(u)->o.push_back(form::option(i->description, i->name));
			}, &found)
										 : p.pa_context_get_source_info_list(c, [](pa_context *, const pa_source_info *i, int end, void *u) {
				auto *f = static_cast<Found *>(u);
				if (!end && (i->monitor_of_sink != PA_INVALID_INDEX) == (f->kind == 1))
					f->o.push_back(form::option(i->description, i->name));
			}, &found);
			while (op && p.pa_operation_get_state(op) == PA_OPERATION_RUNNING && now_ns() < limit)
				if (p.pa_mainloop_iterate(m, 0, nullptr) == 0)
					sleep_ms(1);
			if (op)
				p.pa_operation_unref(op);
		}
		p.pa_context_disconnect(c);
	}
	p.pa_context_unref(c);
	p.pa_mainloop_free(m);
	return found.o;
}
const pa_sample_spec SPEC = {PA_SAMPLE_FLOAT32LE, RATE, 2};
class Capture : public Source {
	std::thread thread;
	std::atomic<bool> quit{false};
	void update() override
	{
		stop();
		quit = false;
		thread = std::thread([this, s = settings, out = kind == "pulse_output_capture"] {
			name_thread("nora-captura");
			Pulse &p = pulse();
			bool told = false;
			while (!quit) {
				Str want = text(s, "device_id", "default");
				if (want == "default" && out)
					want = "@DEFAULT_MONITOR@";
				pa_buffer_attr a = {uint32_t(-1), uint32_t(-1), uint32_t(-1), uint32_t(-1), RATE / 100 * 8};
				int why = 0;
				pa_simple *c = p.ok ? p.pa_simple_new(nullptr, "Nora's Broadcaster", PA_STREAM_RECORD, want == "default" ? nullptr : want.c_str(), "Captura", &SPEC, nullptr, &a, &why) : nullptr;
				if (!c && !told) {
					told = true;
					event("aviso", {{"fuente", id}, {"texto", "No pude abrir el sonido de «" + name + "». Sigo intentando."}});
				}
				float b[RATE / 100 * 2];
				while (c && !quit && p.pa_simple_read(c, b, sizeof b, &why) >= 0) {
					told = false;
					pa_usec_t late = p.pa_simple_get_latency(c, &why);
					line->write(b, RATE / 100, now_ns() - std::min<uint64_t>(late, 500000) * 1000 - SEC / 100);
				}
				if (c)
					p.pa_simple_free(c);
				for (int i = 0; i < 10 && !quit; i++)
					sleep_ms(100);
			}
		});
	}
	void stop()
	{
		quit = true;
		if (thread.joinable())
			thread.join();
	}

public:
	~Capture() override { stop(); }
};
json fields(bool out)
{
	json o = devices(out);
	o.insert(o.begin(), form::option("Predeterminado", "default"));
	return json::array({form::choice("device_id", "Dispositivo", o)});
}
Register mic({"pulse_input_capture", "pulse_input_capture", "Captura de entrada de audio", false, true, false, {{"device_id", "default"}}, [](const json &, Source *) { return fields(false); }, maker<Capture>()});
Register desktop({"pulse_output_capture", "pulse_output_capture", "Captura de salida de audio", false, true, false, {{"device_id", "default"}}, [](const json &, Source *) { return fields(true); }, maker<Capture>()});

/// Suena por un aparato. Guarda poco: es para escucharse sin retraso.
struct Speaker {
	std::mutex lock;
	std::condition_variable news;
	std::deque<float> held;
	bool alive = true;
	Str device;
	std::thread thread;
	explicit Speaker(Str d) : device(std::move(d)), thread([this] { run(); }) {}
	~Speaker()
	{
		{
			std::lock_guard<std::mutex> l(lock);
			alive = false;
		}
		news.notify_all();
		thread.join();
	}
	void run()
	{
		Pulse &p = pulse();
		pa_buffer_attr a = {uint32_t(-1), RATE / 20 * 8, uint32_t(-1), uint32_t(-1), uint32_t(-1)};
		pa_simple *c = p.ok ? p.pa_simple_new(nullptr, "Nora's Broadcaster", PA_STREAM_PLAYBACK, device.empty() || device == "default" ? nullptr : device.c_str(), "Escucha", &SPEC, nullptr, &a, nullptr) : nullptr;
		std::unique_lock<std::mutex> l(lock);
		while (alive) {
			news.wait(l, [&] { return !alive || !held.empty(); });
			std::vector<float> b(held.begin(), held.end());
			held.clear();
			l.unlock();
			if (c && !b.empty())
				p.pa_simple_write(c, b.data(), b.size() * 4, nullptr);
			l.lock();
		}
		l.unlock();
		if (c)
			p.pa_simple_free(c);
	}
};
Str chosen = "default";
}
void set_monitor(const Str &, const Str &device) { chosen = device; }
json monitor_devices() { return devices(2); }
std::function<void(const float *, int)> open_speaker()
{
	auto s = std::make_shared<Speaker>(chosen);
	return [s](const float *x, int n) {
		std::lock_guard<std::mutex> l(s->lock);
		if (s->held.size() < RATE / 5)
			s->held.insert(s->held.end(), x, x + n * 2);
		s->news.notify_one();
	};
}
#endif
