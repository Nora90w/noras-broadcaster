// Hace hablar las voces nuevas (Supertonic 3). Queda abierto mientras el chat habla, porque abrir los modelos tarda más que decir
// un mensaje corto; la app lo cierra cuando pasa un rato callado, y entonces no gasta memoria.
// nora-voz <carpeta> <pasos>. Por la entrada, cada mensaje: «voz.bin velocidad trozos» y luego un trozo de texto por línea, ya
// convertido en números. Por la salida, un WAV por mensaje. Se cierra al terminar la entrada. La app prepara los números en src-tauri/src/natural.rs.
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
	if (n < 3)
		return 2;
	std::string dir = a[1];
	int steps = std::clamp(atoi(a[2]), 2, 20);
	api = OrtGetApiBase()->GetApi(ORT_API_VERSION);
	if (!api)
		return 4;
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
#endif
	OrtEnv *env;
	OrtSessionOptions *o;
	check(api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "voz", &env));
	check(api->DisableTelemetryEvents(env));
	check(api->CreateSessionOptions(&o));
	check(api->SetIntraOpNumThreads(o, 2));
	check(api->AddSessionConfigEntry(o, "session.intra_op.allow_spinning", "0")); // sin gastar procesador mientras espera
	check(api->DisableCpuMemArena(o));
	check(api->CreateCpuMemoryInfo(OrtDeviceAllocator, OrtMemTypeDefault, &memory));
	Model duration(env, o, dir + "/duration_predictor.onnx"), text(env, o, dir + "/text_encoder.onnx"), vector(env, o, dir + "/vector_estimator.onnx"), voice(env, o, dir + "/vocoder.onnx");

	for (std::string head; std::getline(std::cin, head);) {
		std::istringstream h(head);
		std::string name;
		int lines = 0;
		float speed = 1;
		if (!(h >> name >> speed >> lines))
			return 2;
		speed = std::clamp(speed, 0.5f, 2.0f);
		std::vector<float> style(STYLE), pace(PACE), sound;
		FILE *f = fopen((dir + "/" + name).c_str(), "rb");
		if (!f || fread(style.data(), 4, STYLE, f) != STYLE || fread(pace.data(), 4, PACE, f) != PACE)
			return 3;
		fclose(f);
		std::mt19937 dice(7);
		std::normal_distribution<float> normal;
		Value st = tensor(style, {1, 50, 256}), sp = tensor(pace, {1, 8, 16});
		for (std::string line; lines > 0 && std::getline(std::cin, line); lines--) {
			std::istringstream s(line);
			std::vector<int64_t> ids;
			for (int64_t x; s >> x;)
				ids.push_back(x);
			if (ids.empty())
				continue;
			int64_t T = int64_t(ids.size());
			std::vector<float> seen(ids.size(), 1.0f);
			Value id = tensor(ids, {1, T}), mask = tensor(seen, {1, 1, T});
			float seconds = duration.run({"text_ids", "style_dp", "text_mask"}, {id.v, sp.v, mask.v}).floats()[0] / speed;
			seconds = std::clamp(seconds, 0.2f, 60.0f);
			Value words = text.run({"text_ids", "style_ttl", "text_mask"}, {id.v, st.v, mask.v});
			size_t samples = size_t(seconds * RATE);
			int64_t length = int64_t(samples + CHUNK - 1) / CHUNK;
			std::vector<float> noise(size_t(CHANNELS * length)), all(size_t(length), 1.0f), total{float(steps)};
			for (float &x : noise)
				x = normal(dice);
			Value whole = tensor(all, {1, 1, length}), many = tensor(total, {1});
			for (int i = 0; i < steps; i++) {
				std::vector<float> at{float(i)};
				Value x = tensor(noise, {1, CHANNELS, length}), step = tensor(at, {1});
				Value y = vector.run({"noisy_latent", "text_emb", "style_ttl", "text_mask", "latent_mask", "current_step", "total_step"}, {x.v, words.v, st.v, mask.v, whole.v, step.v, many.v});
				memcpy(noise.data(), y.floats(), noise.size() * 4);
			}
			Value x = tensor(noise, {1, CHANNELS, length}), y = voice.run({"latent"}, {x.v});
			if (!sound.empty())
				sound.insert(sound.end(), RATE / 4, 0.0f);
			float *w = y.floats();
			sound.insert(sound.end(), w, w + std::min(samples, y.count()));
		}
		// El volumen lo empareja la app; aquí solo se cuida que no se recorte.
		float top = 0.9f;
		for (float x : sound)
			top = std::max(top, std::fabs(x));
		std::vector<int16_t> pcm;
		pcm.reserve(sound.size());
		for (float x : sound)
			pcm.push_back(int16_t(std::lround(x * 0.9f / top * 32767)));
		uint32_t bytes = uint32_t(pcm.size() * 2), w[11] = {0x46464952, bytes + 36, 0x45564157, 0x20746d66, 16, 0x00010001, RATE, RATE * 2, 0x00100002, 0x61746164, bytes};
		fwrite(w, 1, sizeof w, stdout);
		fwrite(pcm.data(), 2, pcm.size(), stdout);
		if (fflush(stdout))
			return 5;
	}
	return 0;
}
