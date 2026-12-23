// Filtros de sonido. Trabajan en bloques de dos canales a 48 kHz.
#include "sonido.h"
#include <algorithm>
extern "C" {
#include "../terceros/rnnoise/rnnoise.h"
#include "../terceros/speexdsp/speex/speex_preprocess.h"
}

namespace {
float gain_of(double db) { return float(std::pow(10, db / 20)); }
float db_of(float v) { return 20 * std::log10(std::max(v, 1e-7f)); }
/// Cuánto queda por muestra para llegar en ese tiempo.
float pace_of(double ms) { return ms <= 0 ? 0 : float(std::exp(-1 / (RATE * ms / 1000))); }

struct Gain : SoundFilter {
	float k;
	explicit Gain(float k) : k(k) {}
	void run(float *s, int n) override
	{
		for (int i = 0; i < n * 2; i++)
			s[i] *= k;
	}
};
/// Graves hasta 800 Hz, agudos desde 5 kHz y lo que queda al medio.
struct Bands : SoundFilter {
	float low, mid, high, a, b, l[2][4] = {}, h[2][4] = {}, late[2][3] = {};
	explicit Bands(const json &s) : low(gain_of(num(s, "low"))), mid(gain_of(num(s, "mid"))), high(gain_of(num(s, "high"))), a(float(2 * std::sin(M_PI * 800 / RATE))), b(float(2 * std::sin(M_PI * 5000 / RATE))) {}
	void run(float *s, int n) override
	{
		for (int i = 0; i < n; i++)
			for (int c = 0; c < 2; c++) {
				float &x = s[i * 2 + c], u = x, v = x;
				for (int k = 0; k < 4; k++) {
					l[c][k] += a * (u - l[c][k]) + 1e-15f, h[c][k] += b * (v - h[c][k]) + 1e-15f;
					u = l[c][k], v = h[c][k];
				}
				float top = late[c][2] - v, middle = late[c][2] - (top + u);
				late[c][2] = late[c][1], late[c][1] = late[c][0], late[c][0] = x;
				x = u * low + middle * mid + top * high;
			}
	}
};
/// Junta trozos de 10 ms, que es lo que piden los dos limpiadores.
struct Clean : SoundFilter {
	static constexpr int STEP = 480;
	std::deque<float> in[2], out[2];
	Clean()
	{
		for (auto &o : out)
			o.assign(STEP, 0);
	}
	virtual void step(int channel, float *x) = 0; // de -32768 a 32767
	void run(float *s, int n) override
	{
		for (int c = 0; c < 2; c++) {
			for (int i = 0; i < n; i++)
				in[c].push_back(s[i * 2 + c] * 32768);
			while (in[c].size() >= STEP) {
				float x[STEP];
				std::copy(in[c].begin(), in[c].begin() + STEP, x);
				in[c].erase(in[c].begin(), in[c].begin() + STEP);
				step(c, x);
				for (float v : x)
					out[c].push_back(v / 32768);
			}
			for (int i = 0; i < n; i++) {
				s[i * 2 + c] = out[c].empty() ? 0 : out[c].front();
				if (!out[c].empty())
					out[c].pop_front();
			}
		}
	}
};
struct Rnn : Clean {
	DenoiseState *d[2] = {rnnoise_create(nullptr), rnnoise_create(nullptr)};
	~Rnn() override { rnnoise_destroy(d[0]), rnnoise_destroy(d[1]); }
	void step(int c, float *x) override { rnnoise_process_frame(d[c], x, x); }
};
struct Speex : Clean {
	SpeexPreprocessState *d[2];
	explicit Speex(int level)
	{
		for (auto &x : d)
			x = speex_preprocess_state_init(STEP, RATE), speex_preprocess_ctl(x, SPEEX_PREPROCESS_SET_NOISE_SUPPRESS, &level);
	}
	~Speex() override { speex_preprocess_state_destroy(d[0]), speex_preprocess_state_destroy(d[1]); }
	void step(int c, float *x) override
	{
		spx_int16_t s[STEP];
		for (int i = 0; i < STEP; i++)
			s[i] = spx_int16_t(std::lrint(std::clamp(x[i], -32768.f, 32767.f)));
		speex_preprocess_run(d[c], s);
		std::copy(s, s + STEP, x);
	}
};
struct Gate : SoundFilter {
	float open_at, close_at, up, down, level = 0, gain = 0, held = 0, hold, fall = 1 - pace_of(100);
	bool open = false;
	explicit Gate(const json &s)
		: open_at(gain_of(num(s, "open_threshold"))), close_at(gain_of(num(s, "close_threshold"))), up(float(1000 / (RATE * std::max(0.1, num(s, "attack_time"))))), down(float(1000 / (RATE * std::max(0.1, num(s, "release_time"))))),
		  hold(float(num(s, "hold_time") * RATE / 1000))
	{
	}
	void run(float *s, int n) override
	{
		for (int i = 0; i < n; i++, s += 2) {
			float now = std::max(std::abs(s[0]), std::abs(s[1]));
			level = std::max(level, now) - level * fall * (now < level);
			if (level > open_at && !open)
				open = true;
			if (level < close_at && open)
				open = false, held = 0;
			gain = open ? std::min(1.f, gain + up) : ++held > hold ? std::max(0.f, gain - down) : gain;
			s[0] *= gain, s[1] *= gain;
		}
	}
};
/// Compresor y limitador: baja lo que pasa del umbral.
struct Squash : SoundFilter {
	float threshold, slope, up, down, out, level = 0;
	std::weak_ptr<Line> other;
	Squash(const json &s, bool limit) : threshold(float(num(s, "threshold"))), slope(limit ? 1 : float(1 - 1 / std::max(1.0, num(s, "ratio", 10)))), up(pace_of(limit ? 0.1 : num(s, "attack_time", 6))), down(pace_of(num(s, "release_time", 60))), out(limit ? 1 : gain_of(num(s, "output_gain")))
	{
		Str name = text(s, "sidechain_source", "none");
		if (!limit && name != "none")
			for (auto &[_, u] : world.sources)
				if (u.source && u.source->name == name)
					other = u.source->line;
	}
	void run(float *s, int n) override
	{
		std::vector<float> key;
		bool aside = false;
		if (auto o = other.lock()) {
			std::unique_lock<std::mutex> l(o->lock, std::try_to_lock);
			if (l)
				key = o->last;
			key.resize(size_t(n) * 2), aside = true;
		}
		for (int i = 0; i < n; i++, s += 2) {
			float now = aside ? std::max(std::abs(key[size_t(i) * 2]), std::abs(key[size_t(i) * 2 + 1])) : std::max(std::abs(s[0]), std::abs(s[1]));
			float k = now > level ? up : down;
			level = now + k * (level - now);
			float g = std::min(0.f, slope * (threshold - db_of(level)));
			g = gain_of(g) * out;
			s[0] *= g, s[1] *= g;
		}
	}
};
/// Expansor: baja lo que no llega al umbral. El ascendente sube lo bajo hasta acercarlo.
struct Spread : SoundFilter {
	float threshold, ratio, up, down, out, knee, level = 0, gain = 0, rms_k = pace_of(20);
	bool rms, upward;
	Spread(const json &s, bool upward)
		: threshold(float(num(s, "threshold"))), ratio(float(num(s, "ratio", 2))), up(pace_of(num(s, "attack_time", 10))), down(pace_of(num(s, "release_time", 50))), out(gain_of(num(s, "output_gain"))), knee(float(num(s, "knee_width", 10))), rms(text(s, "detector", "RMS") == "RMS"),
		  upward(upward)
	{
	}
	void run(float *s, int n) override
	{
		for (int i = 0; i < n; i++, s += 2) {
			float now = std::max(std::abs(s[0]), std::abs(s[1]));
			level = rms ? rms_k * level + (1 - rms_k) * now * now : std::max(now, level * down);
			float db = rms ? db_of(std::sqrt(level)) : db_of(level), diff = threshold - db, want = 0;
			if (!upward)
				want = diff > 0 ? std::max((1 - ratio) * diff, -60.f) : 0;
			else if (diff > -knee / 2 && db > -90) {
				// La curva entra de a poco alrededor del umbral. No sube el silencio.
				float over = knee > 0 && diff < knee / 2 ? (diff + knee / 2) * (diff + knee / 2) / (2 * knee) : diff;
				want = std::min(over * (1 - ratio), std::max(0.f, (db + 90) / 2));
			}
			float k = want > gain ? up : down;
			gain = want + k * (gain - want);
			float g = gain_of(gain) * out;
			s[0] *= g, s[1] *= g;
		}
	}
};
/// Acompaña al retraso de imagen de la misma fuente.
struct Later : SoundFilter {
	std::deque<float> held;
	explicit Later(double ms) { held.assign(size_t(std::max(0.0, ms) * RATE / 1000) * 2, 0); }
	void run(float *s, int n) override
	{
		held.insert(held.end(), s, s + n * 2);
		std::copy(held.begin(), held.begin() + n * 2, s);
		held.erase(held.begin(), held.begin() + n * 2);
	}
};
}
std::shared_ptr<SoundFilter> sound_filter(const Str &kind, const json &s)
{
	if (kind == "gain_filter")
		return std::make_shared<Gain>(gain_of(num(s, "db")));
	if (kind == "invert_polarity_filter")
		return std::make_shared<Gain>(-1.f);
	if (kind == "basic_eq_filter")
		return std::make_shared<Bands>(s);
	if (kind.starts_with("noise_suppress_filter"))
		return text(s, "method", "rnnoise") == "speex" ? std::shared_ptr<SoundFilter>(std::make_shared<Speex>(whole(s, "suppress_level", -30))) : std::make_shared<Rnn>();
	if (kind == "noise_gate_filter")
		return std::make_shared<Gate>(s);
	if (kind == "compressor_filter" || kind == "limiter_filter")
		return std::make_shared<Squash>(s, kind == "limiter_filter");
	if (kind == "expander_filter" || kind == "upward_compressor_filter")
		return std::make_shared<Spread>(s, kind == "upward_compressor_filter");
	if (kind == "async_delay_filter")
		return std::make_shared<Later>(num(s, "delay_ms"));
	return nullptr;
}
