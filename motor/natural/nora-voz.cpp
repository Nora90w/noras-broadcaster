// Hace hablar las voces nuevas (Supertonic 3) y se cierra. Se abre para cada mensaje: callado, el bot no gasta memoria.
// nora-voz <carpeta> <voz.bin> <pasos> <velocidad>. Por la entrada, un trozo de texto por línea, ya convertido en números.
// Por la salida, el sonido en WAV. La app prepara los números en src-tauri/src/natural.rs.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "onnxruntime_c_api.h"

static const OrtApi *api;
static void check(OrtStatus *s)
{
	if (!s)
		return;
	fprintf(stderr, "%s\n", api->GetErrorMessage(s));
	exit(1);
}
constexpr int RATE = 44100, CHUNK = 512 * 6, CHANNELS = 24 * 6, STYLE = 50 * 256, PACE = 8 * 16;
static OrtMemoryInfo *memory;

struct Value {
	OrtValue *v = nullptr;
	Value() = default;
	Value(Value &&o) : v(o.v) { o.v = nullptr; }
	Value &operator=(Value &&o) { std::swap(v, o.v); return *this; }
	~Value() { if (v) api->ReleaseValue(v); }
	float *floats() { float *p; check(api->GetTensorMutableData(v, (void **)&p)); return p; }
	size_t count()
	{
		OrtTensorTypeAndShapeInfo *i;
		size_t n;
		check(api->GetTensorTypeAndShape(v, &i));
		check(api->GetTensorShapeElementCount(i, &n));
		api->ReleaseTensorTypeAndShapeInfo(i);
		return n;
	}
};
template <class T> Value tensor(std::vector<T> &d, std::vector<int64_t> shape)
{
	Value x;
	check(api->CreateTensorWithDataAsOrtValue(memory, d.data(), d.size() * sizeof(T), shape.data(), shape.size(), sizeof(T) == 8 ? ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64 : ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &x.v));
	return x;
}
struct Model {
	OrtSession *s = nullptr;
	char *out = nullptr;
	Model(OrtEnv *env, OrtSessionOptions *o, const std::string &file)
	{
#ifdef _WIN32
		std::wstring f(file.begin(), file.end()); // la carpeta llega como ruta relativa y sin tildes
#else
		const std::string &f = file;
#endif
		check(api->CreateSession(env, f.c_str(), o, &s));
		OrtAllocator *a;
		check(api->GetAllocatorWithDefaultOptions(&a));
		check(api->SessionGetOutputName(s, 0, a, &out));
	}
	~Model() { api->ReleaseSession(s); }
	Value run(std::vector<const char *> names, std::vector<const OrtValue *> in)
	{
		Value r;
		const char *o[] = {out};
		check(api->Run(s, nullptr, names.data(), in.data(), in.size(), o, 1, &r.v));
		return r;
	}
};

int main(int n, char **a)
{
	if (n < 5)
		return 2;
	std::string dir = a[1];
	int steps = std::clamp(atoi(a[3]), 2, 20);
	float speed = std::clamp(float(atof(a[4])), 0.5f, 2.0f);
	std::vector<float> style(STYLE), pace(PACE);
	FILE *f = fopen(a[2], "rb");
	if (!f || fread(style.data(), 4, STYLE, f) != STYLE || fread(pace.data(), 4, PACE, f) != PACE)
		return 3;
	fclose(f);
	api = OrtGetApiBase()->GetApi(ORT_API_VERSION);
	if (!api)
		return 4;
	OrtEnv *env;
	OrtSessionOptions *o;
	check(api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "voz", &env));
	check(api->DisableTelemetryEvents(env));
	check(api->CreateSessionOptions(&o));
	check(api->SetIntraOpNumThreads(o, 2));
	check(api->AddSessionConfigEntry(o, "session.intra_op.allow_spinning", "0")); // sin gastar procesador mientras espera
	check(api->DisableCpuMemArena(o));
	check(api->CreateCpuMemoryInfo(OrtDeviceAllocator, OrtMemTypeDefault, &memory));

	std::vector<std::vector<int64_t>> parts;
	for (std::string line; std::getline(std::cin, line);) {
		std::istringstream s(line);
		std::vector<int64_t> ids;
		for (int64_t x; s >> x;)
			ids.push_back(x);
		if (!ids.empty())
			parts.push_back(ids);
	}
	std::vector<float> sound;
	std::mt19937 dice(7);
	std::normal_distribution<float> normal;
	struct Part {
		std::vector<float> noise;
		int64_t length;
		size_t samples;
	};
	std::vector<Part> made;
	// Cada modelo se suelta antes de abrir el siguiente que pesa: así usa menos memoria.
	{
		Model duration(env, o, dir + "/duration_predictor.onnx"), text(env, o, dir + "/text_encoder.onnx"), vector(env, o, dir + "/vector_estimator.onnx");
		Value st = tensor(style, {1, 50, 256}), sp = tensor(pace, {1, 8, 16});
		for (auto &ids : parts) {
			int64_t T = int64_t(ids.size());
			std::vector<float> seen(ids.size(), 1.0f);
			Value id = tensor(ids, {1, T}), mask = tensor(seen, {1, 1, T});
			float seconds = duration.run({"text_ids", "style_dp", "text_mask"}, {id.v, sp.v, mask.v}).floats()[0] / speed;
			seconds = std::clamp(seconds, 0.2f, 60.0f);
			Value words = text.run({"text_ids", "style_ttl", "text_mask"}, {id.v, st.v, mask.v});
			Part p;
			p.samples = size_t(seconds * RATE), p.length = int64_t(p.samples + CHUNK - 1) / CHUNK;
			p.noise.resize(size_t(CHANNELS * p.length));
			for (float &x : p.noise)
				x = normal(dice);
			std::vector<float> all(size_t(p.length), 1.0f), total{float(steps)};
			Value whole = tensor(all, {1, 1, p.length}), many = tensor(total, {1});
			for (int i = 0; i < steps; i++) {
				std::vector<float> at{float(i)};
				Value x = tensor(p.noise, {1, CHANNELS, p.length}), step = tensor(at, {1});
				Value y = vector.run({"noisy_latent", "text_emb", "style_ttl", "text_mask", "latent_mask", "current_step", "total_step"}, {x.v, words.v, st.v, mask.v, whole.v, step.v, many.v});
				memcpy(p.noise.data(), y.floats(), p.noise.size() * 4);
			}
			made.push_back(std::move(p));
		}
	}
	{
		Model voice(env, o, dir + "/vocoder.onnx");
		for (Part &p : made) {
			Value x = tensor(p.noise, {1, CHANNELS, p.length}), y = voice.run({"latent"}, {x.v});
			if (!sound.empty())
				sound.insert(sound.end(), RATE / 4, 0.0f);
			float *w = y.floats();
			sound.insert(sound.end(), w, w + std::min(p.samples, y.count()));
		}
	}
	// Todas las voces con el mismo volumen.
	double sum = 0;
	size_t loud = 0;
	for (float x : sound)
		if (std::fabs(x) > 0.02f)
			sum += double(x) * x, loud++;
	float gain = loud ? std::min(4.0f, float(0.11 / std::sqrt(sum / double(loud)))) : 1.0f;
	std::vector<int16_t> pcm;
	pcm.reserve(sound.size());
	for (float x : sound)
		pcm.push_back(int16_t(std::lround(std::clamp(x * gain, -0.97f, 0.97f) * 32767)));
#ifdef _WIN32
	_setmode(_fileno(stdout), _O_BINARY);
#endif
	uint32_t bytes = uint32_t(pcm.size() * 2), h[11] = {0x46464952, bytes + 36, 0x45564157, 0x20746d66, 16, 0x00010001, RATE, RATE * 2, 0x00100002, 0x61746164, bytes};
	fwrite(h, 1, sizeof h, stdout);
	fwrite(pcm.data(), 2, pcm.size(), stdout);
	return fflush(stdout) || pcm.empty();
}
