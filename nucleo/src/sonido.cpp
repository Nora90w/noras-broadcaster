#include "sonido.h"
#include <algorithm>
#include <cstring>

static std::mutex listeners_lock, lines_lock;
static std::vector<Listener *> listeners;
static std::map<Str, std::weak_ptr<Line>> lines;
static std::atomic<bool> alive{true};
/// Cuánto se espera a que lleguen los sonidos antes de mezclar. Crece si alguno llega más tarde.
static std::atomic<uint64_t> patience{SEC / 20};

void listen(Listener *l)
{
	std::lock_guard<std::mutex> g(listeners_lock);
	listeners.push_back(l);
}
void unlisten(Listener *l)
{
	std::lock_guard<std::mutex> g(listeners_lock);
	std::erase(listeners, l);
}

static uint64_t span(int64_t n) { return uint64_t(n) * SEC / RATE; }

void Line::write(const float *s, int n, uint64_t ts)
{
	std::lock_guard<std::mutex> l(lock);
	uint64_t at = uint64_t(int64_t(ts) + shift);
	// Los relojes de los aparatos tiemblan un poco: hasta 70 ms se toma como seguido.
	int64_t jump = next ? int64_t(at - next) : INT64_MAX;
	if (std::abs(jump) < int64_t(SEC * 7 / 100)) {
		// Si se va corriendo de a poco, se corrige con una muestra de más o de menos por bloque.
		if (jump > int64_t(SEC / 50) && n > 1)
			held.push_back(s[0]), held.push_back(s[1]), next += span(1);
		else if (jump < -int64_t(SEC / 50) && n > 1)
			s += 2, n--;
		at = next;
	} else if (held.empty() || jump < 0) {
		held.clear();
		head = at;
	} else {
		held.insert(held.end(), size_t(jump * RATE / int64_t(SEC)) * 2, 0.f);
		at = next = head + span(int64_t(held.size() / 2));
	}
	if (held.empty())
		head = at;
	held.insert(held.end(), s, s + n * 2);
	next = head + span(int64_t(held.size() / 2));
	// Nadie lo está leyendo: no se acumula más de dos segundos, más lo que se atrasó a propósito.
	size_t top = size_t(RATE * 2 + std::max<int64_t>(0, shift) * RATE / int64_t(SEC)) * 2;
	if (held.size() > top) {
		size_t extra = (held.size() - top) & ~size_t(1);
		held.erase(held.begin(), held.begin() + long(extra));
		head += span(int64_t(extra / 2));
	}
}

/// Saca de la línea lo que suena entre `ts` y un bloque después. Lo que falte es silencio.
static bool take(Line &l, float *out, uint64_t ts)
{
	std::lock_guard<std::mutex> g(l.lock);
	if (l.held.empty())
		return false;
	int64_t skip = (int64_t(ts) - int64_t(l.head)) * RATE / int64_t(SEC);
	// Menos de un milisegundo es redondeo.
	if (std::abs(skip) < 48)
		skip = 0;
	if (skip > 0) {
		size_t n = std::min(size_t(skip) * 2, l.held.size());
		l.held.erase(l.held.begin(), l.held.begin() + long(n));
		l.head += span(int64_t(n / 2));
		// Llegó tarde: la próxima vez se espera más.
		if (skip > BLOCK / 4 && patience < SEC * 9 / 10)
			patience += SEC / 50;
	}
	size_t lead = skip < 0 ? size_t(std::min<int64_t>(-skip, BLOCK)) : 0, n = std::min(size_t(BLOCK) - lead, l.held.size() / 2);
	for (size_t i = 0; i < n * 2; i++)
		out[lead * 2 + i] = l.held[i];
	l.held.erase(l.held.begin(), l.held.begin() + long(n * 2));
	l.head += span(int64_t(n));
	return n > 0;
}

void run_audio()
{
	name_thread("nora-sonido");
	std::vector<float> mix[TRACKS], one(BLOCK * 2), mine(BLOCK * 2);
	for (auto &m : mix)
		m.resize(BLOCK * 2);
	uint64_t start = now_ns(), block = 0;
	while (alive) {
		uint64_t ts = start + span(int64_t(block++) * BLOCK), wait = ts + span(BLOCK) + patience;
		uint64_t now = now_ns();
		if (now > wait + SEC) {
			// El equipo estuvo suspendido.
			start = now, block = 0;
			continue;
		}
		sleep_until(wait);
		for (auto &m : mix)
			std::fill(m.begin(), m.end(), 0.f);
		std::vector<std::shared_ptr<Line>> all;
		{
			std::lock_guard<std::mutex> g(lines_lock);
			for (auto &[_, w] : lines)
				if (auto l = w.lock())
					all.push_back(l);
		}
		for (auto &l : all) {
			std::fill(one.begin(), one.end(), 0.f);
			bool any = take(*l, one.data(), ts);
			std::lock_guard<std::mutex> g(l->lock);
			for (auto &f : l->filters)
				if (f->on)
					f->run(one.data(), BLOCK), any = true;
			if (!any) {
				l->now_l = l->now_r = 0, l->last.clear();
				continue;
			}
			// Los cambios de volumen van en rampa: de golpe harían un chasquido.
			float gain = l->mute ? 0 : l->volume * (l->wanted ? 1 : l->level.load()), side = l->balance * 2 - 1;
			float to_l = gain * std::min(1.f, 1 - side), to_r = gain * std::min(1.f, 1 + side), peak = 0;
			for (int i = 0; i < BLOCK; i++) {
				float t = float(i) / BLOCK, a = one[size_t(i) * 2], b = one[size_t(i) * 2 + 1];
				if (l->mono)
					a = b = (a + b) / 2;
				peak = std::max({peak, std::abs(a) * l->volume, std::abs(b) * l->volume});
				one[size_t(i) * 2] = a * (l->now_l + (to_l - l->now_l) * t), one[size_t(i) * 2 + 1] = b * (l->now_r + (to_r - l->now_r) * t);
			}
			l->last = one;
			l->now_l = to_l, l->now_r = to_r;
			// El medidor muestra lo que entra aunque esté silenciado, como en cualquier mezclador.
			l->peak = std::max(l->peak, 20 * std::log10(std::max(peak, 1e-6f)));
			if (l->speaker)
				l->speaker(one.data(), BLOCK);
			if (l->monitor == 1)
				continue;
			for (int k = 0; k < TRACKS; k++)
				if (l->tracks & 1 << k)
					for (size_t i = 0; i < one.size(); i++)
						mix[k][i] += one[i];
		}
		const float *out[TRACKS];
		for (int k = 0; k < TRACKS; k++)
			out[k] = mix[k].data();
		std::lock_guard<std::mutex> g(listeners_lock);
		for (Listener *l : listeners)
			l->hear(out, BLOCK, ts);
	}
}
void stop_audio() { alive = false; }

void apply_audio(const Str &id, Source &s, const json &a, bool wanted)
{
	if (!s.line)
		return;
	{
		std::lock_guard<std::mutex> g(lines_lock);
		lines[id] = s.line;
		std::erase_if(lines, [](auto &x) { return x.second.expired(); });
	}
	std::lock_guard<std::mutex> g(s.line->lock);
	Line &l = *s.line;
	l.wanted = wanted;
	l.volume = float(std::clamp(num(a, "volumen", 1), 0.0, 20.0)), l.mute = flag(a, "mudo"), l.balance = float(std::clamp(num(a, "balance", 0.5), 0.0, 1.0));
	l.mono = flag(a, "mono"), l.tracks = whole(a, "pistas", 1);
	l.shift = int64_t(num(a, "retraso") * 1000000);
	if (l.shift < 0)
		patience = std::max<uint64_t>(patience, uint64_t(-l.shift) + SEC / 20);
	int m = whole(a, "escuchar");
	if (m != l.monitor) {
		l.monitor = m;
		l.speaker = nullptr;
	}
	if (m && !l.speaker)
		l.speaker = open_speaker();
}
void read_meters(const std::function<void(const Str &, float)> &f)
{
	std::lock_guard<std::mutex> g(lines_lock);
	for (auto &[id, w] : lines)
		if (auto l = w.lock()) {
			std::lock_guard<std::mutex> k(l->lock);
			f(id, l->peak);
			l->peak = -INFINITY;
		}
}
