// Sonido en Windows: micrófonos, lo que suena en el equipo, un solo programa, y los parlantes para escuchar.
#ifdef _WIN32
#include "remuestreo.h"
#include "sonido.h"
#include "ventanas_win.h"
#include <algorithm>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
extern "C" {
}
using Microsoft::WRL::ComPtr;

namespace {
const GUID FLOATS = {3, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
const PROPERTYKEY NAME = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};
Str narrow(const wchar_t *w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	Str s(size_t(std::max(1, n)), 0);
	WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	s.resize(s.size() - 1);
	return s;
}
std::wstring wide(const Str &s)
{
	std::wstring w(s.size() + 1, 0);
	w.resize(size_t(std::max(1, MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), int(w.size())))) - 1);
	return w;
}
ComPtr<IMMDeviceEnumerator> enumerator()
{
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	ComPtr<IMMDeviceEnumerator> e;
	CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e));
	return e;
}
ComPtr<IMMDevice> device(const Str &id, EDataFlow flow)
{
	ComPtr<IMMDevice> d;
	auto e = enumerator();
	if (!e)
		return d;
	if (id.empty() || id == "default")
		// El micrófono de fábrica es el que Windows usa para hablar.
		e->GetDefaultAudioEndpoint(flow, flow == eCapture ? eCommunications : eConsole, &d);
	else
		e->GetDevice(wide(id).c_str(), &d);
	return d;
}
json devices(EDataFlow flow)
{
	json o = json::array();
	auto e = enumerator();
	ComPtr<IMMDeviceCollection> all;
	UINT n = 0;
	if (e && SUCCEEDED(e->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &all)))
		all->GetCount(&n);
	for (UINT i = 0; i < n; i++) {
		ComPtr<IMMDevice> d;
		ComPtr<IPropertyStore> p;
		LPWSTR id = nullptr;
		PROPVARIANT v;
		PropVariantInit(&v);
		if (SUCCEEDED(all->Item(i, &d)) && SUCCEEDED(d->GetId(&id)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &p)) && SUCCEEDED(p->GetValue(NAME, &v)) && v.vt == VT_LPWSTR)
			o.push_back(form::option(narrow(v.pwszVal), narrow(id)));
		PropVariantClear(&v);
		CoTaskMemFree(id);
	}
	return o;
}

/// Espera a que Windows abra la captura de un solo programa.
struct Waiter : IActivateAudioInterfaceCompletionHandler, IAgileObject {
	std::atomic<ULONG> refs{1};
	HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	virtual ~Waiter() { CloseHandle(done); }
	ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		ULONG n = --refs;
		if (!n)
			delete this;
		return n;
	}
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override
	{
		if (id == __uuidof(IUnknown) || id == __uuidof(IActivateAudioInterfaceCompletionHandler))
			*out = static_cast<IActivateAudioInterfaceCompletionHandler *>(this);
		else if (id == __uuidof(IAgileObject))
			*out = static_cast<IAgileObject *>(this);
		else
			return *out = nullptr, E_NOINTERFACE;
		AddRef();
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation *) override
	{
		SetEvent(done);
		return S_OK;
	}
};
/// Sonido de un programa y de los que abrió. Windows 10 2004 o posterior.
ComPtr<IAudioClient> client_of(DWORD pid)
{
	struct {
		int kind; // 1: sonido de un proceso
		DWORD pid;
		int mode; // 0: con sus hijos
	} want = {1, pid, 0};
	ComPtr<IAudioClient> c;
	static auto activate = reinterpret_cast<HRESULT(WINAPI *)(LPCWSTR, REFIID, PROPVARIANT *, IActivateAudioInterfaceCompletionHandler *, IActivateAudioInterfaceAsyncOperation **)>(GetProcAddress(LoadLibraryW(L"mmdevapi.dll"), "ActivateAudioInterfaceAsync"));
	if (!activate)
		return c;
	PROPVARIANT v = {};
	v.vt = VT_BLOB, v.blob.cbSize = sizeof want, v.blob.pBlobData = reinterpret_cast<BYTE *>(&want);
	ComPtr<Waiter> w;
	w.Attach(new Waiter);
	ComPtr<IActivateAudioInterfaceAsyncOperation> op;
	if (FAILED(activate(L"VAD\\Process_Loopback", __uuidof(IAudioClient), &v, w.Get(), &op)) || WaitForSingleObject(w->done, 3000) != WAIT_OBJECT_0)
		return c;
	HRESULT r = E_FAIL;
	ComPtr<IUnknown> u;
	if (SUCCEEDED(op->GetActivateResult(&r, &u)) && SUCCEEDED(r))
		u.As(&c);
	return c;
}

/// Una captura en su propio hilo. Si el aparato se desconecta o cambia, vuelve a buscarlo.
class Capture : public Source {
	std::thread thread;
	HANDLE quit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	void update() override
	{
		stop();
		ResetEvent(quit);
		thread = std::thread([this, s = settings, k = kind] { run(s, k); });
	}
	void stop()
	{
		SetEvent(quit);
		if (thread.joinable())
			thread.join();
	}
	bool wait(DWORD ms) { return WaitForSingleObject(quit, ms) == WAIT_OBJECT_0; }
	void run(const json s, const Str k)
	{
		name_thread("nora-captura-sonido");
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		bool told = false;
		while (!wait(0)) {
			HRESULT r = once(s, k);
			if (FAILED(r) && !told && k != "wasapi_process_output_capture") {
				told = true;
				event("aviso", {{"fuente", id}, {"texto", "No pude abrir el sonido de «" + name + "». Sigo intentando."}});
				note(Level::warning, "Sonido: 0x%08lx", r);
			} else if (SUCCEEDED(r))
				told = false;
			if (wait(1000))
				break;
		}
		CoUninitialize();
	}
	/// Captura hasta que algo cambie. Devuelve cómo terminó.
	HRESULT once(const json &s, const Str &k)
	{
		bool mic = k == "wasapi_input_capture", program = k == "wasapi_process_output_capture";
		Str want = text(s, "device_id", "default");
		ComPtr<IAudioClient> c;
		ComPtr<IMMDevice> d;
		LPWSTR current = nullptr;
		HRESULT r;
		HWND window = nullptr;
		if (program) {
			window = find_window(text(s, "window"), whole(s, "priority", 2));
			DWORD pid = 0;
			if (window)
				GetWindowThreadProcessId(window, &pid);
			if (!pid || !(c = client_of(pid)))
				return E_FAIL;
		} else {
			d = device(want, mic ? eCapture : eRender);
			if (!d)
				return E_FAIL;
			if (FAILED(r = d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &c)))
				return r;
			d->GetId(&current);
		}
		Str opened = current ? narrow(current) : "";
		CoTaskMemFree(current);
		WAVEFORMATEXTENSIBLE f = {};
		WAVEFORMATEX *mixed = nullptr;
		if (!program && SUCCEEDED(c->GetMixFormat(&mixed))) {
			memcpy(&f, mixed, std::min(sizeof f, sizeof(WAVEFORMATEX) + mixed->cbSize));
			CoTaskMemFree(mixed);
		} else {
			f.Format = {WAVE_FORMAT_IEEE_FLOAT, 2, RATE, RATE * 8, 8, 32, 0};
		}
		HANDLE news = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		std::shared_ptr<void> drop(news, CloseHandle);
		DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (mic ? 0 : AUDCLNT_STREAMFLAGS_LOOPBACK);
		if (FAILED(r = c->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, program ? 0 : 10000000, 0, &f.Format, nullptr)) || FAILED(r = c->SetEventHandle(news)))
			return r;
		ComPtr<IAudioCaptureClient> in;
		if (FAILED(r = c->GetService(IID_PPV_ARGS(&in))))
			return r;
		bool floats = f.Format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (f.Format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && f.SubFormat == FLOATS);
		AVSampleFormat sample = floats ? AV_SAMPLE_FMT_FLT : f.Format.wBitsPerSample == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32;
		AVChannelLayout from;
		if (f.Format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && f.dwChannelMask && __builtin_popcount(f.dwChannelMask) == f.Format.nChannels)
			av_channel_layout_from_mask(&from, f.dwChannelMask);
		else
			av_channel_layout_default(&from, f.Format.nChannels);
		SwrContext *swr = to_stereo(from, sample, int(f.Format.nSamplesPerSec), RATE);
		if (!swr || FAILED(r = c->Start())) {
			swr_free(&swr);
			return E_FAIL;
		}
		std::vector<float> out;
		uint64_t checked = now_ns();
		HANDLE both[] = {quit, news};
		r = S_OK;
		// Lo que suena en el equipo no avisa cuando hay silencio: se revisa igual cada 20 ms.
		while (WaitForMultipleObjects(2, both, FALSE, 20) != WAIT_OBJECT_0) {
			UINT32 n = 0;
			while (SUCCEEDED(r = in->GetNextPacketSize(&n)) && n) {
				BYTE *data = nullptr;
				DWORD how = 0;
				UINT64 at = 0, qpc = 0;
				if (FAILED(r = in->GetBuffer(&data, &n, &how, &at, &qpc)))
					break;
				out.resize(size_t(swr_get_out_samples(swr, int(n))) * 2);
				uint8_t *o[] = {reinterpret_cast<uint8_t *>(out.data())};
				const uint8_t *i[] = {data};
				int made = swr_convert(swr, o, int(out.size() / 2), how & AUDCLNT_BUFFERFLAGS_SILENT ? nullptr : i, int(n));
				if (how & AUDCLNT_BUFFERFLAGS_SILENT) {
					made = int(int64_t(n) * RATE / f.Format.nSamplesPerSec);
					out.assign(size_t(made) * 2, 0);
				}
				uint64_t now = now_ns(), mine = now - uint64_t(n) * SEC / f.Format.nSamplesPerSec;
				// La hora que da el aparato es más pareja; si no tiene sentido, vale la de llegada.
				uint64_t theirs = how & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR ? 0 : qpc * 100;
				if (made > 0)
					line->write(out.data(), made, flag(s, "use_device_timing", !mic) && theirs + SEC > now && theirs < now + SEC / 10 ? theirs : mine);
				in->ReleaseBuffer(n);
			}
			if (FAILED(r))
				break;
			if (uint64_t now = now_ns(); now - checked > SEC) {
				checked = now;
				if (window && !IsWindow(window))
					break;
				// Cambió el aparato principal del equipo.
				if (!program && (want.empty() || want == "default")) {
					auto fresh = device(want, mic ? eCapture : eRender);
					LPWSTR x = nullptr;
					if (fresh && SUCCEEDED(fresh->GetId(&x)) && narrow(x) != opened) {
						CoTaskMemFree(x);
						break;
					}
					CoTaskMemFree(x);
				}
			}
		}
		c->Stop();
		swr_free(&swr);
		return r;
	}

public:
	~Capture() override
	{
		stop();
		CloseHandle(quit);
	}
};
Register mic({"wasapi_input_capture", "wasapi_input_capture", "Captura de entrada audio", false, true, false, {{"device_id", "default"}, {"use_device_timing", false}},
	[](const json &, Source *) {
		json o = devices(eCapture);
		o.insert(o.begin(), form::option("Predeterminado", "default"));
		return json::array({form::choice("device_id", "Dispositivo", o), form::toggle("use_device_timing", "Usar marcas de tiempo del dispositivo")});
	},
	maker<Capture>()});
Register desktop({"wasapi_output_capture", "wasapi_output_capture", "Captura de salida de audio", false, true, false, {{"device_id", "default"}, {"use_device_timing", true}},
	[](const json &, Source *) {
		json o = devices(eRender);
		o.insert(o.begin(), form::option("Predeterminado", "default"));
		return json::array({form::choice("device_id", "Dispositivo", o), form::toggle("use_device_timing", "Usar marcas de tiempo del dispositivo")});
	},
	maker<Capture>()});
Register program({"wasapi_process_output_capture", "wasapi_process_output_capture", "Captura de audio de aplicación (BETA)", false, true, false, {{"window", ""}, {"priority", 2}},
	[](const json &, Source *) { return json::array({form::choice("window", "Ventana", window_options()), form::choice("priority", "Prioridad de captura de ventana", priorities(), "entero")}); }, maker<Capture>()});

/// Suena por un aparato. Guarda poco: es para escucharse sin retraso.
class Speaker {
	std::thread thread;
	std::mutex lock;
	std::deque<float> held;
	std::atomic<bool> alive{true};
	Str id;
	void run()
	{
		name_thread("nora-parlante");
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		while (alive) {
			play();
			for (int i = 0; alive && i < 10; i++)
				Sleep(100);
		}
		CoUninitialize();
	}
	void play()
	{
		auto d = device(id, eRender);
		ComPtr<IAudioClient> c;
		ComPtr<IAudioRenderClient> out;
		WAVEFORMATEX f = {WAVE_FORMAT_IEEE_FLOAT, 2, RATE, RATE * 8, 8, 32, 0};
		// Windows adapta los 48 kHz a lo que use el aparato.
		if (!d || FAILED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &c)) ||
			FAILED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, 0x80000000 /* AUTOCONVERTPCM */ | 0x08000000 /* SRC_DEFAULT_QUALITY */, 600000, 0, &f, nullptr)) || FAILED(c->GetService(IID_PPV_ARGS(&out))) || FAILED(c->Start()))
			return;
		UINT32 size = 0, pad = 0;
		c->GetBufferSize(&size);
		while (alive) {
			Sleep(5);
			if (FAILED(c->GetCurrentPadding(&pad)))
				return;
			std::lock_guard<std::mutex> l(lock);
			UINT32 n = std::min(size - pad, UINT32(held.size() / 2));
			BYTE *b;
			if (!n || FAILED(out->GetBuffer(n, &b)))
				continue;
			std::copy(held.begin(), held.begin() + n * 2, reinterpret_cast<float *>(b));
			held.erase(held.begin(), held.begin() + n * 2);
			out->ReleaseBuffer(n, 0);
		}
		c->Stop();
	}

public:
	explicit Speaker(Str i) : id(std::move(i)) { thread = std::thread([this] { run(); }); }
	~Speaker()
	{
		alive = false;
		thread.join();
	}
	void play(const float *s, int n)
	{
		std::lock_guard<std::mutex> l(lock);
		held.insert(held.end(), s, s + n * 2);
		if (held.size() > RATE / 5)
			held.erase(held.begin(), held.end() - RATE / 10);
	}
};
Str chosen = "default";
}
void set_monitor(const Str &, const Str &device) { chosen = device; }
json monitor_devices() { return devices(eRender); }
std::function<void(const float *, int)> open_speaker()
{
	auto s = std::make_shared<Speaker>(chosen);
	return [s](const float *x, int n) { s->play(x, n); };
}
#endif
