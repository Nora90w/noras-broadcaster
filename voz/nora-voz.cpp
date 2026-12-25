// Hace hablar las voces nuevas (Supertonic 3). Queda abierto mientras el chat habla, porque abrir los modelos tarda más que decir
// un mensaje corto; la app lo cierra cuando pasa un rato callado, y entonces no gasta memoria.
// Los modelos (400 MB) se leen del disco a medida que hacen falta, sin copiarlos a la memoria: así ocupa unos 45 MB en vez de 480, y si
// el equipo necesita esa memoria, el sistema la recupera sola. Para eso se guardan una vez en el formato .ort de ONNX Runtime.
// nora-voz <carpeta> preparar: hace solo esa conversión.
// nora-voz <carpeta> <pasos>. Por la entrada, cada mensaje: «voz.bin velocidad trozos» y luego un trozo de texto por línea, ya
// convertido en números. Por la salida, un WAV por mensaje. Se cierra al terminar la entrada. La app prepara los números en src-tauri/src/natural.rs.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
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
namespace fs = std::filesystem;
static OrtEnv *env;
static OrtSessionOptions *options(const std::vector<std::pair<const char *, const char *>> &more)
{
	OrtSessionOptions *o;
	check(api->CreateSessionOptions(&o));
	check(api->SetIntraOpNumThreads(o, 2));
	check(api->AddSessionConfigEntry(o, "session.intra_op.allow_spinning", "0")); // sin gastar procesador mientras espera
	check(api->DisableCpuMemArena(o));
	for (auto &[k, v] : more)
		check(api->AddSessionConfigEntry(o, k, v));
	return o;
}
/// Deja «nombre.ort» y borra «nombre.onnx», que ya no hace falta. Se escribe con otro nombre: si se corta, no queda un modelo a medias.
static void prepare(const fs::path &ort)
{
	fs::path from = ort, half = ort;
	from.replace_extension(".onnx"), half.replace_extension(".mitad");
	std::error_code e;
	if (!fs::exists(from, e))
		return;
	if (!fs::exists(ort, e)) {
		OrtSessionOptions *o = options({{"session.save_model_format", "ORT"}});
		// Solo mejoras que sirven en cualquier procesador: el archivo puede acabar en otro equipo.
		check(api->SetSessionGraphOptimizationLevel(o, ORT_ENABLE_EXTENDED));
		check(api->SetOptimizedModelFilePath(o, half.c_str()));
		OrtSession *s;
		check(api->CreateSession(env, from.c_str(), o, &s));
		api->ReleaseSession(s);
		api->ReleaseSessionOptions(o);
		fs::rename(half, ort, e);
		if (e)
			return;
	}
	fs::remove(from, e);
}
/// Un archivo visto como memoria, solo para leer.
static const void *map(const fs::path &file, size_t &size)
{
	std::error_code e;
	size = size_t(fs::file_size(file, e));
	if (e || !size)
		return nullptr;
#ifdef _WIN32
	HANDLE f = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (f == INVALID_HANDLE_VALUE)
		return nullptr;
	HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
	const void *p = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : nullptr;
	if (m)
		CloseHandle(m);
	CloseHandle(f);
	return p;
#else
	int f = open(file.c_str(), O_RDONLY);
	void *p = f < 0 ? MAP_FAILED : mmap(nullptr, size, PROT_READ, MAP_SHARED, f, 0);
	close(f);
	return p == MAP_FAILED ? nullptr : p;
#endif
}
static void unmap(const void *p, [[maybe_unused]] size_t size)
{
#ifdef _WIN32
	UnmapViewOfFile(p);
#else
	munmap(const_cast<void *>(p), size);
#endif
}
struct Model {
	OrtSession *s = nullptr;
	char *out = nullptr;
	Model(OrtSessionOptions *o, const fs::path &ort)
	{
		size_t size;
		if (const void *data = map(ort, size)) {
			if (OrtStatus *bad = api->CreateSessionFromArray(env, data, size, o, &s)) {
				// Dañado o de otra versión: se quita, y la app ofrece bajarlo de nuevo.
				fprintf(stderr, "%s\n", api->GetErrorMessage(bad));
				unmap(data, size);
				std::error_code e;
				fs::remove(ort, e);
				exit(6);
			}
		} else { // sin convertir, por ejemplo si no cupo en el disco: habla igual, con más memoria
			fs::path from = ort;
			check(api->CreateSession(env, from.replace_extension(".onnx").c_str(), options({}), &s));
		}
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
	check(api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "voz", &env));
	check(api->DisableTelemetryEvents(env));
	const fs::path folder(dir); // llega como ruta relativa y sin tildes
	const char *files[] = {"duration_predictor.ort", "text_encoder.ort", "vector_estimator.ort", "vocoder.ort"};
	if (std::string(a[2]) == "preparar") {
		for (const char *f : files)
			prepare(folder / f);
		return 0;
	}
	OrtSessionOptions *o = options({{"session.use_ort_model_bytes_directly", "1"}, {"session.use_ort_model_bytes_for_initializers", "1"}});
	check(api->CreateCpuMemoryInfo(OrtDeviceAllocator, OrtMemTypeDefault, &memory));
	Model duration(o, folder / files[0]), text(o, folder / files[1]), vector(o, folder / files[2]), voice(o, folder / files[3]);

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
