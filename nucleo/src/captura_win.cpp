// Pantalla, ventanas y juegos en Windows.
// La pantalla se copia con la duplicación de DXGI, dentro de la tarjeta. Las ventanas, con Windows.Graphics.Capture;
// donde ese servicio está apagado, la propia ventana se dibuja aparte (PrintWindow) en otro hilo.
// Los juegos se toman por su ventana o por la pantalla: no se mete nada dentro del juego.
#ifdef _WIN32
#include "ventanas_win.h"
#include <algorithm>
#include <deque>
#include <set>
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi1_2.h>
#include "color_monitor.h"
#include <inspectable.h>
#include <tlhelp32.h>
#include <winstring.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

/// La textura de Direct3D que hay detrás.
ID3D11Texture2D *texture_of(const Texture &t);
Tex shared_texture(int w, int h, Format f, void **handle);

namespace {
Str narrow(const wchar_t *w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	Str s(size_t(std::max(1, n)), 0);
	WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	s.resize(s.size() - 1);
	return s;
}
ID3D11Texture2D *raw(const Tex &t) { return texture_of(*t); }

// ---- Puntero
/// 255 tapa, 0 deja ver y 128 invierte lo de abajo.
Shader pointer_paint{"puntero", R"(
float4 paint(float2 uv) {
	float4 c = TEX(0, uv);
	float4 s = TEX(1, p[0].xy + uv * p[0].zw);
	if (c.a > 0.45 && c.a < 0.55 && p[1].x > 0.5)
		return float4(float3(1.0, 1.0, 1.0) - s.rgb, 1.0);
	return float4(c.rgb + s.rgb * (1.0 - c.a), 1.0);
})", {}};
class Pointer {
	HCURSOR last = nullptr;
	Tex tex;
	int hot_x = 0, hot_y = 0;
	bool inverts = false;
	void load(HCURSOR c)
	{
		last = c, tex = nullptr;
		ICONINFO i = {};
		if (!GetIconInfo(c, &i))
			return;
		hot_x = int(i.xHotspot), hot_y = int(i.yHotspot);
		BITMAP b = {};
		HDC dc = GetDC(nullptr);
		auto read = [&](HBITMAP m, int w, int h) {
			std::vector<uint32_t> p(size_t(w) * size_t(h));
			BITMAPINFO f = {};
			f.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
			GetDIBits(dc, m, 0, UINT(h), p.data(), &f, DIB_RGB_COLORS);
			return p;
		};
		std::vector<uint32_t> out;
		int w = 0, h = 0;
		inverts = false;
		if (i.hbmColor && GetObjectW(i.hbmColor, sizeof b, &b)) {
			w = b.bmWidth, h = b.bmHeight;
			out = read(i.hbmColor, w, h);
			// Los punteros viejos no traen opacidad: la dice la máscara.
			if (std::none_of(out.begin(), out.end(), [](uint32_t v) { return v >> 24; })) {
				auto mask = read(i.hbmMask, w, h);
				for (size_t n = 0; n < out.size(); n++) {
					bool see = mask[n] & 0xFFFFFF;
					inverts |= see && (out[n] & 0xFFFFFF);
					out[n] = see ? (out[n] & 0xFFFFFF ? 0x80000000 : 0) : out[n] | 0xFF000000;
				}
			} else
				for (uint32_t &v : out) {
					uint32_t a = v >> 24;
					v = a << 24 | (v >> 16 & 255) * a / 255 << 16 | (v >> 8 & 255) * a / 255 << 8 | (v & 255) * a / 255;
				}
		} else if (GetObjectW(i.hbmMask, sizeof b, &b)) {
			w = b.bmWidth, h = b.bmHeight / 2;
			auto two = read(i.hbmMask, w, b.bmHeight);
			out.resize(size_t(w) * size_t(h));
			for (size_t n = 0; n < out.size(); n++) {
				bool see = two[n] & 0xFFFFFF, light = two[n + out.size()] & 0xFFFFFF;
				inverts |= see && light;
				out[n] = see ? (light ? 0x80000000 : 0) : light ? 0xFFFFFFFF : 0xFF000000;
			}
		}
		ReleaseDC(nullptr, dc);
		if (i.hbmColor)
			DeleteObject(i.hbmColor);
		if (i.hbmMask)
			DeleteObject(i.hbmMask);
		if (w > 0 && h > 0)
			tex = gpu().create(w, h, Format::bgra, false, out.data(), w * 4);
	}

public:
	/// Si el puntero se ve dentro de ese pedazo del escritorio. En un juego casi nunca, y así se ahorra una copia entera.
	static bool inside(int x, int y, int w, int h)
	{
		CURSORINFO c = {};
		c.cbSize = sizeof c;
		const int margin = 256; // un puntero agrandado
		return GetCursorInfo(&c) && (c.flags & CURSOR_SHOWING) && c.ptScreenPos.x > x - margin && c.ptScreenPos.y > y - margin && c.ptScreenPos.x < x + w + margin && c.ptScreenPos.y < y + h + margin;
	}
	/// Cambia si el puntero se movió o es otro.
	static uint64_t where()
	{
		CURSORINFO c = {};
		c.cbSize = sizeof c;
		if (!GetCursorInfo(&c))
			return 0;
		return uint64_t(uint32_t(c.ptScreenPos.x)) << 32 ^ uint64_t(uint32_t(c.ptScreenPos.y)) ^ uint64_t(reinterpret_cast<uintptr_t>(c.hCursor)) << 16 ^ c.flags;
	}
	/// Deja en `out` la imagen `from` con el puntero encima. `x`, `y`: su esquina en el escritorio.
	void draw(Texture &out, const Texture &from, int x, int y)
	{
		gpu().target(out);
		paint(from, Quad::rect(0, 0, float(out.w), float(out.h)), Blend::none, Scaling::point, 1, true, false);
		CURSORINFO c = {};
		c.cbSize = sizeof c;
		if (!GetCursorInfo(&c) || !(c.flags & CURSOR_SHOWING) || !c.hCursor)
			return;
		if (c.hCursor != last)
			load(c.hCursor);
		if (!tex)
			return;
		float px = float(c.ptScreenPos.x - x - hot_x), py = float(c.ptScreenPos.y - y - hot_y), W = float(out.w), H = float(out.h);
		if (px >= W || py >= H || px + float(tex->w) <= 0 || py + float(tex->h) <= 0)
			return;
		Draw d{pointer_paint, {tex.get(), &from}, Quad::rect(px, py, float(tex->w), float(tex->h))};
		d.p = {px / W, py / H, float(tex->w) / W, float(tex->h) / H, inverts ? 1.f : 0.f};
		d.blend = Blend::none, d.smooth = false, d.linear = false;
		gpu().draw(d);
	}
};

// ---- Pantallas
struct Monitor {
	HMONITOR handle;
	RECT at;
	Str id, name;
	bool main;
};
std::vector<Monitor> monitors()
{
	std::vector<Monitor> out;
	EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM to) -> BOOL {
		MONITORINFOEXW i = {};
		i.cbSize = sizeof i;
		if (!GetMonitorInfoW(m, &i))
			return TRUE;
		DISPLAY_DEVICEW d = {};
		d.cb = sizeof d;
		EnumDisplayDevicesW(i.szDevice, 0, &d, EDD_GET_DEVICE_INTERFACE_NAME);
		Str id = narrow(d.DeviceID);
		// El nombre que muestra Windows, como «AOC 24G2».
		Str name = narrow(i.szDevice);
		UINT32 paths = 0, modes = 0;
		if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) == ERROR_SUCCESS) {
			std::vector<DISPLAYCONFIG_PATH_INFO> p(paths);
			std::vector<DISPLAYCONFIG_MODE_INFO> q(modes);
			if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, p.data(), &modes, q.data(), nullptr) == ERROR_SUCCESS)
				for (UINT32 n = 0; n < paths; n++) {
					DISPLAYCONFIG_SOURCE_DEVICE_NAME s = {};
					s.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof s, p[n].sourceInfo.adapterId, p[n].sourceInfo.id};
					DISPLAYCONFIG_TARGET_DEVICE_NAME t = {};
					t.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof t, p[n].targetInfo.adapterId, p[n].targetInfo.id};
					if (DisplayConfigGetDeviceInfo(&s.header) == ERROR_SUCCESS && !wcscmp(s.viewGdiDeviceName, i.szDevice) && DisplayConfigGetDeviceInfo(&t.header) == ERROR_SUCCESS && *t.monitorFriendlyDeviceName)
						name = narrow(t.monitorFriendlyDeviceName);
				}
		}
		reinterpret_cast<std::vector<Monitor> *>(to)->push_back({m, i.rcMonitor, id.empty() ? narrow(i.szDevice) : id, name, bool(i.dwFlags & MONITORINFOF_PRIMARY)});
		return TRUE;
	}, LPARAM(&out));
	return out;
}

/// Huella barata de las pantallas. Preguntar los nombres (`monitors`) detiene unos 40 ms el escritorio y el juego: solo se hace si esto cambió.
Str monitors_mark()
{
	Str out;
	EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM to) -> BOOL {
		MONITORINFOEXW i = {};
		i.cbSize = sizeof i;
		if (GetMonitorInfoW(m, &i))
			reinterpret_cast<Str *>(to)->append(reinterpret_cast<const char *>(&m), sizeof m).append(reinterpret_cast<const char *>(&i), sizeof i);
		return TRUE;
	}, LPARAM(&out));
	return out;
}

/// Mezcla hasta cuatro imágenes, cada una con su peso.
Shader mix_four{"mezcla", R"(
float4 paint(float2 uv) {
	return float4(TEX(0, uv).rgb * p[0].x + TEX(1, uv).rgb * p[0].y + TEX(2, uv).rgb * p[0].z + TEX(3, uv).rgb * p[0].w, 1.0);
})", {}};

// ---- Color del monitor
/// La «intensidad digital» de NVIDIA, la «saturación» de AMD y la tabla de brillo y gamma se aplican cuando la imagen ya va
/// saliendo al monitor: ninguna captura las trae. Se pregunta cuánto puso la persona y se imita.
Shader vivid_paint{"viveza", R"(
float4 paint(float2 uv) {
	float3 c = TEX(0, uv).rgb;
	float l = dot(c, float3(0.299, 0.587, 0.114));
	return float4(saturate(l + (c - l) * p[0].x), 1.0);
})", {}};
/// Lo mismo y además la tabla de brillo y gamma.
Shader look_paint{"viveza y gamma", R"(
float curve(float c) {
	float at = sqrt(saturate(c)) * 15.0;
	int i = min(int(at), 14);
	float x0 = float(i) / 15.0, x1 = float(i + 1) / 15.0;
	float a = p[1 + i / 4][i % 4], b = p[1 + (i + 1) / 4][(i + 1) % 4];
	return lerp(a, b, saturate((c - x0 * x0) / (x1 * x1 - x0 * x0)));
}
float4 paint(float2 uv) {
	float3 c = TEX(0, uv).rgb;
	float l = dot(c, float3(0.299, 0.587, 0.114));
	c = saturate(l + (c - l) * p[0].x);
	return float4(curve(c.r), curve(c.g), curve(c.b), 1.0);
})", {}};
float ask_nvidia(const char *screen)
{
	struct Info {
		UINT version = sizeof(Info) | 0x10000;
		int now = 0, low = 0, high = 0, usual = 0;
	} info;
	static HMODULE lib = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	static auto find = lib ? reinterpret_cast<void *(*)(UINT)>(reinterpret_cast<void *>(GetProcAddress(lib, "nvapi_QueryInterface"))) : nullptr;
	if (!find)
		return 1;
	static auto start = reinterpret_cast<int (*)()>(find(0x0150E828));
	static auto handle_of = reinterpret_cast<int (*)(const char *, void **)>(find(0x35C29134));
	static auto level = reinterpret_cast<int (*)(void *, UINT, Info *)>(find(0x0E45002D));
	static bool ready = start && handle_of && level && start() == 0;
	void *display = nullptr;
	if (!ready || handle_of(screen, &display) || level(display, 0, &info))
		return 1;
	// En el panel va de 0 a 100, con 50 de fábrica: 0 es gris y 100, el doble.
	return level_of(info.now, info.low, info.usual, info.high);
}
/// La biblioteca de pantallas que instala el controlador de AMD.
float ask_amd(const char *screen)
{
	struct Adapter {
		int size, index;
		char udid[256];
		int bus, device, function, vendor;
		char name[256], screen[256];
		int present, exists;
		char path[256], more[256], pnp[256];
		int order;
	};
	struct Display {
		int id, physical, adapter, physical_adapter, controller;
		char name[256], maker[256];
		int type, output, connector, mask, value;
	};
	using Alloc = void *(__stdcall *)(int);
	static HMODULE lib = LoadLibraryExW(L"atiadlxx.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!lib)
		return 1;
	auto get = [](const char *n) { return reinterpret_cast<void *>(GetProcAddress(lib, n)); };
	static auto create = reinterpret_cast<int (*)(Alloc, int, void **)>(get("ADL2_Main_Control_Create"));
	static auto count = reinterpret_cast<int (*)(void *, int *)>(get("ADL2_Adapter_NumberOfAdapters_Get"));
	static auto adapters = reinterpret_cast<int (*)(void *, Adapter *, int)>(get("ADL2_Adapter_AdapterInfo_Get"));
	static auto displays = reinterpret_cast<int (*)(void *, int, int *, Display **, int)>(get("ADL2_Display_DisplayInfo_Get"));
	static auto color = reinterpret_cast<int (*)(void *, int, int, int, int *, int *, int *, int *, int *)>(get("ADL2_Display_Color_Get"));
	static void *context = nullptr;
	static bool ready = create && count && adapters && displays && color && create([](int n) __stdcall -> void * { return calloc(1, size_t(n)); }, 1, &context) == 0;
	int n = 0;
	if (!ready || count(context, &n) || n <= 0 || n > 512)
		return 1;
	std::vector<Adapter> all(size_t(n), Adapter{});
	if (adapters(context, all.data(), int(sizeof(Adapter) * all.size())))
		return 1;
	for (const Adapter &a : all) {
		if (!a.present || strncmp(a.screen, screen, sizeof a.screen))
			continue;
		int many = 0;
		Display *list = nullptr;
		float v = 1;
		if (!displays(context, a.index, &many, &list, 0) && list)
			for (int i = 0; i < many; i++) {
				int now = 0, usual = 0, low = 0, high = 0, step = 0;
				// 2: la pantalla está en uso. 4: saturación.
				if (list[i].adapter == a.index && (list[i].value & 2) && !color(context, a.index, list[i].id, 4, &now, &usual, &low, &high, &step)) {
					v = level_of(now, low, usual, high);
					break;
				}
			}
		free(list);
		return v;
	}
	return 1;
}
/// La biblioteca de control de Intel. Guarda la saturación dentro de una matriz de color, aparte de la tabla de gamma.
float ask_intel(const char *screen)
{
	DISPLAY_DEVICEA card = {}, monitor = {};
	card.cb = monitor.cb = sizeof card;
	bool ours = false;
	for (DWORD i = 0; !ours && EnumDisplayDevicesA(nullptr, i, &card, 0); i++)
		ours = !strcmp(card.DeviceName, screen) && strstr(card.DeviceID, "VEN_8086");
	// El número de salida va en el nombre largo del monitor: «…&UID265988#…».
	if (!ours || !EnumDisplayDevicesA(screen, 0, &monitor, EDD_GET_DEVICE_INTERFACE_NAME))
		return 1;
	const char *uid = strstr(monitor.DeviceID, "UID");
	if (!uid)
		return 1;
	uint32_t output = uint32_t(strtoul(uid + 3, nullptr, 10));
	static HMODULE lib = LoadLibraryExW(L"ControlLib.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!lib)
		return 1;
	auto get = [](const char *n) { return reinterpret_cast<void *>(GetProcAddress(lib, n)); };
	// Solo lo que se usa de cada estructura; el resto es espacio. Todas empiezan con su tamaño.
	struct Start {
		uint32_t size = sizeof(Start), version = 0, wants = 1 << 16 | 1, rest[6] = {};
	};
	struct alignas(8) About {
		uint32_t size = sizeof(About), version = 0, output = 0, rest[47] = {};
	};
	struct alignas(8) Block {
		uint32_t size = sizeof(Block), version = 0, id = 0, kind = 0; // 3 y 4: matriz
		uint32_t inner[2] = {};
		double before[3] = {}, after[3] = {}, matrix[3][3] = {};
	};
	struct alignas(8) Pipe {
		uint32_t size = sizeof(Pipe), version = 0, asks = 0; // 0: qué bloques hay. 1: lo puesto ahora
		uint32_t formats[61] = {}, count = 0, gap = 0;
		Block *blocks = nullptr;
	};
	static_assert(sizeof(Start) == 36 && sizeof(About) == 200 && sizeof(Block) == 144 && offsetof(Block, matrix) == 72 && sizeof(Pipe) == 272 && offsetof(Pipe, count) == 256);
	static auto init = reinterpret_cast<int (*)(Start *, void **)>(get("ctlInit"));
	static auto devices = reinterpret_cast<int (*)(void *, uint32_t *, void **)>(get("ctlEnumerateDevices"));
	static auto outputs = reinterpret_cast<int (*)(void *, uint32_t *, void **)>(get("ctlEnumerateDisplayOutputs"));
	static auto about = reinterpret_cast<int (*)(void *, About *)>(get("ctlGetDisplayProperties"));
	static auto config = reinterpret_cast<int (*)(void *, Pipe *)>(get("ctlPixelTransformationGetConfig"));
	static void *api = nullptr;
	static bool ready = init && devices && outputs && about && config && [] {
		Start a;
		return init(&a, &api) == 0;
	}();
	uint32_t n = 0;
	if (!ready || devices(api, &n, nullptr) || !n || n > 16)
		return 1;
	std::vector<void *> cards(n);
	if (devices(api, &n, cards.data()))
		return 1;
	for (void *c : cards) {
		uint32_t many = 0;
		if (outputs(c, &many, nullptr) || !many || many > 64)
			continue;
		std::vector<void *> all(many);
		if (outputs(c, &many, all.data()))
			continue;
		for (void *o : all) {
			About p;
			if (about(o, &p) || p.output != output)
				continue;
			Pipe can;
			if (config(o, &can) || !can.count || can.count > 32)
				return 1;
			std::vector<Block> blocks(can.count);
			can.blocks = blocks.data();
			if (config(o, &can))
				return 1;
			for (Block b : blocks) {
				if (b.kind != 3 && b.kind != 4)
					continue;
				Pipe now;
				now.asks = 1, now.count = 1, now.blocks = &b;
				if (!config(o, &now))
					if (float s = saturation_of(b.matrix); s != 1)
						return s;
			}
			return 1;
		}
	}
	return 1;
}
Look ask_look(HMONITOR m)
{
	Look look;
	MONITORINFOEXA i = {};
	i.cbSize = sizeof i;
	if (!GetMonitorInfoA(m, &i))
		return look;
	look.vivid = ask_nvidia(i.szDevice);
	if (look.vivid == 1)
		look.vivid = ask_amd(i.szDevice);
	if (look.vivid == 1)
		look.vivid = ask_intel(i.szDevice);
	if (HDC dc = CreateDCA(nullptr, i.szDevice, nullptr, nullptr)) {
		uint16_t ramp[3][256];
		if (GetDeviceGammaRamp(dc, ramp))
			curve_of(ramp, look);
		DeleteDC(dc);
	}
	return look;
}
/// Se pregunta en un hilo aparte y cada diez segundos: el controlador puede tardar y el dibujo no lo espera.
Look look_of(HMONITOR m)
{
	struct Known {
		std::mutex lock;
		Look look;
		std::atomic<uint64_t> at{0};
	};
	static std::mutex lock;
	static std::map<HMONITOR, std::shared_ptr<Known>> all;
	std::shared_ptr<Known> k;
	{
		std::lock_guard<std::mutex> g(lock);
		auto &x = all[m];
		if (!x)
			x = std::make_shared<Known>();
		k = x;
	}
	uint64_t now = now_ns(), at = k->at;
	if ((!at || now - at > 10 * SEC) && k->at.compare_exchange_strong(at, now))
		std::thread([k, m] {
			static std::mutex one;
			std::lock_guard<std::mutex> g(one);
			Look v = ask_look(m);
			std::lock_guard<std::mutex> h(k->lock);
			if (v.vivid != k->look.vivid || v.curved != k->look.curved || v.curve != k->look.curve)
				note(Level::info, "Color del monitor: intensidad %.0f %%, brillo y gamma %s", double(v.vivid * 100), v.curved ? "cambiados" : "de fábrica");
			k->look = v;
		}).detach();
	std::lock_guard<std::mutex> g(k->lock);
	return k->look;
}

/// Copia de una pantalla. Windows deja una sola por programa, así que la comparten todas las fuentes.
/// Un hilo aparte la recibe con la hora en que salió cada imagen y deja lista la que toca a cada cuadro del video. Mirar
/// solo al dibujar daba saltos: Windows entrega cada imagen con una demora que cambia, y a veces la nueva no había llegado.
class Duplicate {
	/// Lo comparten el hilo y las fuentes: así cerrar una fuente no espera al hilo.
	struct Side {
		HMONITOR monitor;
		std::atomic<bool> stop{false};
		std::atomic<uint64_t> due{0}; // hora del último cuadro dibujado
		// Lo que sigue se toca con la tarjeta en uso.
		struct Ready {
			uint64_t due; // cuadro del video
			Tex tex;
			uint64_t mark;
		};
		std::deque<Ready> ready; // del más viejo al más nuevo
		struct Shot {
			Tex tex;
			ComPtr<ID3D11Texture2D> twin; // la misma, vista desde el otro acceso a la tarjeta
		};
		std::vector<Shot> pool;
		/// Una textura que nadie esté usando.
		Shot spare(int w, int h, ID3D11Device *twin)
		{
			std::erase_if(pool, [&](const Shot &s) { return s.tex.use_count() == 1 && (s.tex->w != w || s.tex->h != h || !s.twin != !twin); });
			for (Shot &s : pool)
				if (s.tex.use_count() == 1 && !s.twin == !twin)
					return s;
			Shot s;
			if (twin) {
				HANDLE handle = nullptr;
				s.tex = shared_texture(w, h, Format::bgra, &handle);
				if (!s.tex || FAILED(twin->OpenSharedResource(handle, IID_PPV_ARGS(&s.twin))))
					return {};
			} else
				s.tex = gpu().create(w, h, Format::bgra, false);
			if (s.tex)
				pool.push_back(s);
			return s;
		}
		DXGI_MODE_ROTATION rotation = DXGI_MODE_ROTATION_IDENTITY;
	};
	/// Lo que solo usa el hilo.
	struct Taker {
		std::shared_ptr<Side> me;
		ComPtr<IDXGIOutputDuplication> dup;
		ComPtr<ID3D11Device> other; // cuando la pantalla cuelga de otra tarjeta, o para tener un acceso aparte a la misma
		bool same = true; // ese acceso es a la misma tarjeta
		bool refused = false; // la tarjeta no deja compartir imágenes entre accesos
		ComPtr<ID3D11DeviceContext> other_ctx;
		ComPtr<ID3D11Texture2D> bridge;
		int failed = 0;
		uint64_t beat = SEC / 60; // cada cuánto cambia la pantalla
		/// A muchos fps, el codificador ocupa la tarjeta justo cuando llega una imagen y se pierde la siguiente.
		/// Con un acceso propio, la captura no lo espera. Gasta algo más de memoria: por eso solo a más de 120.
		bool apart() const { return !refused && world.fps > 120 * world.den; }
		void open()
		{
			auto *mine = static_cast<ID3D11Device *>(gpu().device());
			ComPtr<IDXGIFactory1> factory;
			CreateDXGIFactory1(IID_PPV_ARGS(&factory));
			ComPtr<IDXGIDevice> dxgi;
			ComPtr<IDXGIAdapter> own;
			mine->QueryInterface(IID_PPV_ARGS(&dxgi));
			DXGI_ADAPTER_DESC card = {};
			if (dxgi && SUCCEEDED(dxgi->GetAdapter(&own)))
				own->GetDesc(&card);
			ComPtr<IDXGIAdapter1> a;
			for (UINT i = 0; factory && factory->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; i++) {
				ComPtr<IDXGIOutput> o;
				for (UINT n = 0; a->EnumOutputs(n, &o) != DXGI_ERROR_NOT_FOUND; n++) {
					DXGI_OUTPUT_DESC d;
					if (FAILED(o->GetDesc(&d)) || d.Monitor != me->monitor)
						continue;
					DXGI_ADAPTER_DESC1 b;
					a->GetDesc1(&b);
					other = nullptr, other_ctx = nullptr, bridge = nullptr;
					ID3D11Device *use = mine;
					same = b.AdapterLuid.LowPart == card.AdapterLuid.LowPart && b.AdapterLuid.HighPart == card.AdapterLuid.HighPart;
					{
						// Lo compartido con el acceso anterior ya no sirve.
						Using u;
						std::erase_if(me->pool, [](const Side::Shot &s) { return bool(s.twin); });
					}
					if (same && apart()) {
						D3D_FEATURE_LEVEL got;
						if (SUCCEEDED(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &other, &got, &other_ctx))) {
							use = other.Get();
							if (ComPtr<IDXGIDevice> x; SUCCEEDED(other.As(&x)))
								x->SetGPUThreadPriority(7);
						} else
							refused = true;
					}
					if (b.AdapterLuid.LowPart != card.AdapterLuid.LowPart || b.AdapterLuid.HighPart != card.AdapterLuid.HighPart) {
						D3D_FEATURE_LEVEL got;
						if (FAILED(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &other, &got, &other_ctx)))
							return;
						use = other.Get();
					}
					ComPtr<IDXGIOutput1> o1;
					HRESULT r = o.As(&o1);
					if (SUCCEEDED(r))
						r = o1->DuplicateOutput(use, &dup);
					{
						Using u;
						me->rotation = d.Rotation;
					}
					// Al cambiar de fuente, la copia anterior tarda un momento en soltarse.
					if (SUCCEEDED(r)) {
						failed = 0;
						DXGI_OUTDUPL_DESC of;
						dup->GetDesc(&of);
						DXGI_RATIONAL hz = of.ModeDesc.RefreshRate;
						if (hz.Numerator && hz.Denominator)
							beat = std::clamp<uint64_t>(SEC * hz.Denominator / hz.Numerator, SEC / 1000, SEC / 20);
					}
					else if (++failed == 20)
						note(Level::warning, "No pude copiar la pantalla con DXGI (0x%08lx). Sigo intentando.", r);
					return;
				}
			}
		}
		/// Lo que mostró la pantalla, con su hora, del más viejo al más nuevo. Solo con «movimiento suave».
		std::deque<std::pair<uint64_t, Tex>> seen;
		std::vector<Tex> mixed;
		/// Con «movimiento suave», cada cuadro lleva todo lo que se vio entre el anterior y él, según cuánto duró en pantalla.
		/// Así un juego a 200 se ve parejo en un video a 60, aunque no sea múltiplo.
		Tex blend(uint64_t from, uint64_t until)
		{
			while (seen.size() > 1 && seen[1].first <= from)
				seen.pop_front();
			std::vector<std::pair<Tex, float>> use;
			for (size_t i = 0; i < seen.size() && seen[i].first < until; i++) {
				uint64_t a = std::max(seen[i].first, from), b = i + 1 < seen.size() ? std::min(seen[i + 1].first, until) : until;
				if (b > a)
					use.push_back({seen[i].second, float(b - a)});
			}
			// Más de dieciséis imágenes por cuadro no se notan.
			while (use.size() > 16)
				for (size_t i = 1; i < use.size(); i++)
					use.erase(use.begin() + long(i));
			Using u;
			size_t made = 0;
			while (use.size() > 1) {
				std::vector<std::pair<Tex, float>> next;
				for (size_t i = 0; i < use.size(); i += 4) {
					size_t n = std::min<size_t>(4, use.size() - i);
					if (n == 1) {
						next.push_back(use[i]);
						continue;
					}
					// Una que no esté mostrando nadie. La de este cuadro queda tomada por `ready`.
					const Texture &like = *use[i].first;
					Tex to;
					std::erase_if(mixed, [&](const Tex &t) { return t.use_count() == 1 && (t->w != like.w || t->h != like.h); });
					for (Tex &t : mixed)
						if (t.use_count() == 1)
							to = t;
					if (!to && (to = gpu().create(like.w, like.h, Format::bgra, true)))
						mixed.push_back(to);
					if (!to)
						return use.back().first;
					float all = 0;
					Draw d{mix_four, {}, Quad::rect(0, 0, float(like.w), float(like.h))};
					for (size_t k = 0; k < n; k++)
						all += use[i + k].second;
					for (size_t k = 0; k < 4; k++)
						d.tex[k] = use[i + std::min(k, n - 1)].first.get(), d.p[k] = k < n ? use[i + k].second / all : 0;
					d.blend = Blend::none, d.smooth = false;
					gpu().target(*to);
					gpu().draw(d);
					next.push_back({to, all}), made++;
				}
				use = std::move(next);
			}
			if (made)
				gpu().flush();
			return use.empty() ? nullptr : use[0].first;
		}
		Tex copy(ID3D11Texture2D *t)
		{
			D3D11_TEXTURE2D_DESC d;
			t->GetDesc(&d);
			D3D11_MAPPED_SUBRESOURCE m = {};
			if (other && same) {
				Side::Shot s;
				{
					Using u;
					s = me->spare(int(d.Width), int(d.Height), other.Get());
				}
				if (!s.tex) {
					refused = true;
					return nullptr;
				}
				other_ctx->CopyResource(s.twin.Get(), t);
				other_ctx->Flush();
				return s.tex;
			}
			if (other) {
				// De una tarjeta a la otra se pasa por la RAM.
				D3D11_TEXTURE2D_DESC was = {};
				if (bridge)
					bridge->GetDesc(&was);
				if (was.Width != d.Width || was.Height != d.Height) {
					D3D11_TEXTURE2D_DESC s = d;
					s.BindFlags = 0, s.MiscFlags = 0, s.Usage = D3D11_USAGE_STAGING, s.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
					bridge = nullptr;
					other->CreateTexture2D(&s, nullptr, &bridge);
				}
				if (!bridge)
					return nullptr;
				other_ctx->CopyResource(bridge.Get(), t);
				if (FAILED(other_ctx->Map(bridge.Get(), 0, D3D11_MAP_READ, 0, &m)))
					return nullptr;
			}
			Tex to;
			{
				Using u;
				to = me->spare(int(d.Width), int(d.Height), nullptr).tex;
				if (to && other)
					gpu().update(*to, m.pData, int(m.RowPitch));
				else if (to) {
					ComPtr<ID3D11DeviceContext> ctx;
					static_cast<ID3D11Device *>(gpu().device())->GetImmediateContext(&ctx);
					ctx->CopyResource(raw(to), t);
					ctx->Flush(); // si no, Windows no puede escribir la imagen siguiente hasta que se dibuje
				}
			}
			if (other)
				other_ctx->Unmap(bridge.Get(), 0);
			return to;
		}
		/// Si lo único que cambió es la ventana de la app, bastan unas diez imágenes por segundo, o treinta al grabar o transmitir:
		/// la vista previa se muestra a sí misma, y cada dibujo pedía otro.
		bool only_mine(const DXGI_OUTDUPL_FRAME_INFO &info, uint64_t &at)
		{
			Box b = own_window();
			if (b.right <= b.left || !info.TotalMetadataBufferSize)
				return false;
			MONITORINFO m = {};
			m.cbSize = sizeof m;
			GetMonitorInfoW(me->monitor, &m);
			std::vector<uint8_t> room(info.TotalMetadataBufferSize);
			UINT moved = 0, dirty = 0;
			if (FAILED(dup->GetFrameMoveRects(UINT(room.size()), reinterpret_cast<DXGI_OUTDUPL_MOVE_RECT *>(room.data()), &moved)) || moved || FAILED(dup->GetFrameDirtyRects(UINT(room.size()), reinterpret_cast<RECT *>(room.data()), &dirty)))
				return false;
			for (auto *r = reinterpret_cast<RECT *>(room.data()), *end = r + dirty / sizeof(RECT); r < end; r++)
				if (r->left + m.rcMonitor.left < b.left || r->top + m.rcMonitor.top < b.top || r->right + m.rcMonitor.left > b.right || r->bottom + m.rcMonitor.top > b.bottom)
					return false;
			uint64_t now = now_ns();
			if (now - at < (any_output() ? SEC / 31 : SEC / 10))
				return true;
			at = now;
			return false;
		}
		void run()
		{
			name_thread("pantalla");
			SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
			// Cada cuadro muestra lo que había en la pantalla este rato antes. Ese margen absorbe la demora de Windows.
			constexpr uint64_t LEAD = 10000000, BEFORE = 5000000, LAST = 1000000;
			Tex now_tex, next_tex; // la del cuadro que se arma, y una que ya es del siguiente
			uint64_t now_at = 0, next_at = 0, done = 0, now_mark = 0, next_mark = 0;
			bool mine = false; // la última imagen que llegó solo cambió la ventana de la app
			uint64_t own_at = 0; // cuándo se tomó la última imagen en que solo cambió la ventana de la app
			uint64_t last = 0, next_try = 0; // la hora de la última imagen de la pantalla, y cuándo buscar otra
			// Si se pide justo cuando la pantalla cambia, Windows la retiene unos 2 ms y se salta la imagen siguiente.
			constexpr uint64_t SETTLE = 300000;
			auto settled = [&](uint64_t t) {
				uint64_t part = last && t > last ? (t - last) % beat : SETTLE;
				return part < SETTLE ? t + SETTLE - part : part > beat - SETTLE ? t + beat - part + SETTLE : t;
			};
			struct Image {
				uint64_t out = 0; // cuándo salió en la pantalla
				Tex tex;
				uint64_t mark = 0;
			};
			std::deque<Image> line; // las que esperan su turno
			int fps = 0, den = 0;
			bool in_turn = false, sparse = false;
			int seen_gaps = 0; // imágenes con que se midió `gap`
			double stale = 0;
			double gap = 0; // cada cuánto llega una imagen nueva
			// Cuánto se corre el momento ideal para caer sobre los cambios de la pantalla y no entre dos: ahí el menor retraso
			// alterna entre la imagen de antes y la de después, y el movimiento sale a tirones aunque no se repita ninguna.
			double shift = 0;
			// Con un juego en marcha no hay descanso: pedir pocas veces y siempre a la misma altura del cambio de la pantalla deja
			// pasar imágenes, hasta 200 ms seguidos. Solo descansa si la pantalla lleva un rato quieta o cambia solo la ventana de la app.
			auto rest = [&](uint64_t now) {
				uint64_t step = SEC * uint64_t(world.den) / uint64_t(world.fps), quiet = last && now > last ? now - last : 0;
				if (!mine && quiet < std::max<uint64_t>(SEC / 5, 3 * step))
					return uint64_t(0);
				return std::min(std::max(uint64_t(gap), quiet) * 2 / 5, step);
			};
			/// Busca una imagen nueva, sin esperar. Falso si no hay.
			auto ask = [&](uint64_t now, Image &i) {
				DXGI_OUTDUPL_FRAME_INFO info;
				ComPtr<IDXGIResource> got;
				// Sin espera: mientras Windows espera una imagen, nadie más puede usar la tarjeta y el dibujo se atrasa.
				HRESULT r = dup->AcquireNextFrame(0, &info, &got);
				if (r == DXGI_ERROR_WAIT_TIMEOUT) {
					// Las imágenes llegan poco después de cada cambio de la pantalla; el resto del tiempo no hay qué buscar.
					uint64_t part = last && now > last ? (now - last) % beat : 0;
					next_try = part < 1500000 || sparse ? now + 400000 : now + beat - part + SETTLE;
					// Si llegan pocas, buscar dos o tres veces por cada una alcanza: Windows guarda la última con su hora.
					if (in_turn)
						next_try = std::max(next_try, now + rest(now));
					return false;
				}
				if (FAILED(r)) {
					// Cambió la resolución, se pidió permiso de administrador o entró un juego en pantalla completa.
					dup = nullptr;
					return false;
				}
				ComPtr<ID3D11Texture2D> t;
				// Sin hora, solo se movió el puntero.
				bool fresh = info.LastPresentTime.QuadPart || !now_tex;
				if (fresh && now_tex) {
					uint64_t was = own_at;
					fresh = !only_mine(info, own_at);
					mine = !fresh || own_at != was;
				}
				if (fresh && SUCCEEDED(got.As(&t))) {
					i.out = info.LastPresentTime.QuadPart ? at(info.LastPresentTime) : now;
					if (sparse) {
						// Al pedir una por cuadro no se ve cada cuánto llegan. Si la última ya era vieja, el juego va más lento: hay que volver a medir.
						if ((stale = stale * 0.98 + (now > i.out + beat * 8 / 5)) > 3)
							stale = 0, seen_gaps = 0;
					} else if (last && i.out > last && i.out - last < SEC / 2)
						seen_gaps++, gap += (double(i.out - last) / std::max(1u, info.AccumulatedFrames) - gap) * (gap ? 0.1 : 1);
					last = i.out, next_try = i.out + (in_turn ? std::max(beat, rest(now)) : beat) + SETTLE;
					if ((i.tex = copy(t.Get())))
						i.mark = new_mark();
				}
				t = nullptr, got = nullptr;
				dup->ReleaseFrame();
				return bool(i.tex);
			};
			while (!me->stop) {
				uint64_t step = SEC * uint64_t(world.den) / uint64_t(world.fps), base = me->due;
				// El cuadro siguiente al último que se armó, en el mismo compás que el dibujo.
				uint64_t due = base + step;
				if (done > base)
					due = base + ((done - base + step / 2) / step + 1) * step;
				if (due > base + LEAD + 3 * step) {
					sleep_ms(2); // el dibujo está detenido
					continue;
				}
				if (dup && same && bool(other) != apart())
					dup = nullptr; // cambiaron los fps
				if (!dup) {
					open();
					if (!dup) {
						sleep_ms(failed > 20 ? 500 : 20);
						continue;
					}
				}
				uint64_t beat = this->beat;
				// Si la pantalla cambia al menos tres veces cada dos cuadros, basta con pedir una sola imagen en el momento justo:
				// la última que haya media vuelta después es la más cercana. Así no se copian las que no se usan.
				bool all = world.smooth && step >= beat + beat / 2;
				// Si llegan más o menos tantas imágenes como cuadros se graban, elegir la más cercana repite una y se salta otra
				// cada vez que los dos compases se cruzan. Ahí se muestran todas, una por una y en orden.
				if (fps != world.fps || den != world.den)
					fps = world.fps, den = world.den, in_turn = false, gap = 0, seen_gaps = 0;
				sparse = !all && 2 * step >= 3 * beat && seen_gaps >= 40 && gap < 1.4 * double(beat);
				in_turn = !all && !sparse && gap > step * (in_turn ? 0.85 : 0.93);
				// Al llegar al borde se pasa de una vez a la imagen de al lado: un solo salto, y no varios seguidos de ida y vuelta.
				double turn = std::clamp(gap, double(beat), std::max(double(beat), double(step))); // de una imagen a la siguiente
				double most = std::min(0.6 * turn, 4000000.0), least = most - 1.2 * turn;
				shift = all || in_turn ? 0 : shift > most ? shift - turn : shift < least ? shift + turn : shift;
				uint64_t until = due - LEAD + int64_t(shift);
				uint64_t enough = until - std::min(until, beat / 2), limit = std::min(due - LAST, until + beat / 2 + 2000000);
				// Se pide un poco antes de la media vuelta: el hilo despierta hasta 1,5 ms tarde, y si se pasa ya está la siguiente.
				uint64_t when = until + beat * 3 / 8;
				// Antes de esa ventana, Windows va juntando las imágenes y entrega solo la última.
				nap_until(sparse ? std::min(when, due - 2 * LAST) : until - (all ? step : std::min(BEFORE, step)));
				if (!all)
					seen.clear();
				if (!in_turn)
					line.clear();
				else {
					if (next_tex)
						line.push_back({next_at, std::move(next_tex), next_mark}), next_tex = nullptr;
					// Cuánto puede apartarse una imagen de su momento antes de repetir o saltarse una.
					uint64_t old = std::max(beat + beat / 20, step * 3 / 4), ahead = std::min<uint64_t>(old, LEAD - 2000000);
					while (!me->stop && dup) {
						while (!line.empty() && line.front().out + old < until)
							line.pop_front();
						if (!line.empty() && line.front().out <= until + ahead) {
							now_tex = line.front().tex, now_at = line.front().out, now_mark = line.front().mark;
							line.pop_front();
							break;
						}
						uint64_t now = now_ns();
						if (!line.empty() || now >= until + ahead + 1500000 || now + LAST >= due)
							break;
						if (next_try = settled(std::max(now, next_try)); next_try > now) {
							nap_until(std::min(next_try, due - LAST));
							continue;
						}
						if (Image i; ask(now, i))
							line.push_back(i);
					}
				}
				if (next_tex)
					now_tex = std::move(next_tex), now_at = next_at, now_mark = next_mark, next_tex = nullptr;
				bool tried = false; // aunque el hilo despierte tarde, se pide una vez: mejor una imagen a destiempo que repetir
				while (!me->stop && dup && !in_turn) {
					uint64_t now = now_ns();
					// Si la guardada también se pasa de este cuadro, no hay nada que esperar.
					bool late = now + LAST >= due;
					if ((late && tried) || (now_tex && (now_at > until || (all && now >= limit))) || (sparse && now_tex && ((tried && now >= limit) || now_at >= enough)))
						break;
					if (next_try = settled(std::max(now, next_try)); next_try > now && !late) {
						nap_until(std::min(next_try, due - LAST));
						continue;
					}
					tried = true;
					Image i;
					if (!ask(now, i))
						continue;
					// Si se pasó de la hora, gana la más cercana: puede que el hilo haya despertado tarde.
					bool early = !sparse && now_tex && i.out > until && i.out - until > until - now_at;
					if (all)
						seen.emplace_back(i.out, i.tex);
					(early ? next_tex : now_tex) = i.tex, (early ? next_at : now_at) = i.out, (early ? next_mark : now_mark) = i.mark;
					if (early)
						break;
				}
				if (now_tex) {
					Tex show = now_tex;
					uint64_t mark = now_mark;
					double off = std::clamp(double(int64_t(now_at - until)), -0.5 * turn, 0.5 * turn);
					shift += 0.05 * off;
					if (all)
						if (Tex b = blend(until - step, until); b && b != now_tex)
							show = b, mark = new_mark();
					Using u;
					me->ready.push_back({due, show, mark});
					while (me->ready.size() > 8)
						me->ready.pop_front();
				}
				done = due;
			}
			Using u;
			now_tex = next_tex = nullptr, line.clear(), seen.clear(), mixed.clear();
		}
		static uint64_t at(LARGE_INTEGER c)
		{
			static const LARGE_INTEGER hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
			return uint64_t(c.QuadPart / hz.QuadPart) * SEC + uint64_t(c.QuadPart % hz.QuadPart) * SEC / uint64_t(hz.QuadPart);
		}
	};
	std::shared_ptr<Side> side = std::make_shared<Side>();
	Tex turned;
	Tex flat;

public:
	explicit Duplicate(HMONITOR m)
	{
		side->monitor = m, side->due = now_ns();
		std::thread([me = side] { Taker t; t.me = me; t.run(); }).detach();
	}
	~Duplicate() { side->stop = true; }
	uint64_t mark = 0; // la de la última imagen entregada
	/// La imagen que toca a este cuadro. Con la tarjeta en uso.
	Tex take(uint64_t now)
	{
		side->due = now;
		auto &q = side->ready;
		uint64_t half = SEC * uint64_t(world.den) / uint64_t(world.fps) / 2;
		uint64_t was = mark;
		while (!q.empty() && (!flat || q.front().due <= now + half))
			flat = std::move(q.front().tex), mark = q.front().mark, q.pop_front();
		if (!flat || side->rotation <= DXGI_MODE_ROTATION_IDENTITY)
			return flat;
		if (mark != was || !turned)
			turn(*flat, side->rotation);
		return turned;
	}

private:
	void turn(const Texture &flat, DXGI_MODE_ROTATION rotation)
	{
		bool side = rotation != DXGI_MODE_ROTATION_ROTATE180;
		int W = side ? flat.h : flat.w, H = side ? flat.w : flat.h;
		if (!turned || turned->w != W || turned->h != H)
			turned = gpu().create(W, H, Format::bgra, true);
		Quad q = Quad::rect(0, 0, float(W), float(H));
		const float uv[3][4][2] = {{{0, 1}, {0, 0}, {1, 1}, {1, 0}}, {{1, 1}, {0, 1}, {1, 0}, {0, 0}}, {{1, 0}, {1, 1}, {0, 0}, {0, 1}}};
		memcpy(q.uv, uv[rotation - DXGI_MODE_ROTATION_ROTATE90], sizeof q.uv);
		gpu().target(*turned);
		paint(flat, q, Blend::none, Scaling::point, 1, true, false);
	}
};
std::shared_ptr<Duplicate> duplicate_of(HMONITOR m)
{
	static std::map<HMONITOR, std::weak_ptr<Duplicate>> all;
	auto p = all[m].lock();
	if (!p)
		all[m] = p = std::make_shared<Duplicate>(m);
	return p;
}

// ---- Windows.Graphics.Capture. mingw no trae estas interfaces completas: se declaran según la documentación de Windows.
// Fuera del espacio sin nombre: ahí el compilador daría por hecho que nadie las implementa.
}
namespace wgc {
struct Size32 {
	INT32 w, h;
};
struct Item32 : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_DisplayName(HSTRING *) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_Size(Size32 *) = 0;
	virtual HRESULT STDMETHODCALLTYPE add_Closed(void *, INT64 *) = 0;
	virtual HRESULT STDMETHODCALLTYPE remove_Closed(INT64) = 0;
};
struct Interop : IUnknown {
	virtual HRESULT STDMETHODCALLTYPE CreateForWindow(HWND, REFIID, void **) = 0;
	virtual HRESULT STDMETHODCALLTYPE CreateForMonitor(HMONITOR, REFIID, void **) = 0;
};
struct Snap : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get_Surface(IInspectable **) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_SystemRelativeTime(INT64 *) = 0;
	virtual HRESULT STDMETHODCALLTYPE get_ContentSize(Size32 *) = 0;
};
struct Session : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE StartCapture() = 0;
};
/// Sirve para IGraphicsCaptureSession2 y 3: las dos tienen un solo sí o no.
struct Switch : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE get(boolean *) = 0;
	virtual HRESULT STDMETHODCALLTYPE put(boolean) = 0;
};
struct Pool : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE Recreate(IInspectable *, INT32, INT32, Size32) = 0;
	virtual HRESULT STDMETHODCALLTYPE TryGetNextFrame(Snap **) = 0;
	virtual HRESULT STDMETHODCALLTYPE add_FrameArrived(void *, INT64 *) = 0;
	virtual HRESULT STDMETHODCALLTYPE remove_FrameArrived(INT64) = 0;
	virtual HRESULT STDMETHODCALLTYPE CreateCaptureSession(Item32 *, Session **) = 0;
};
struct PoolMaker : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE CreateFreeThreaded(IInspectable *, INT32, INT32, Size32, Pool **) = 0;
};
struct Access : IUnknown {
	virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID, void **) = 0;
};
struct Closable : IInspectable {
	virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};
}
namespace {
using namespace wgc;
const GUID ID_INTEROP = {0x3628e81b, 0x3cac, 0x4c60, {0xb7, 0xf4, 0x23, 0xce, 0x0e, 0x0c, 0x33, 0x56}};
const GUID ID_ITEM = {0x79c3f95b, 0x31f7, 0x4ec2, {0xa4, 0x64, 0x63, 0x2e, 0xf5, 0xd3, 0x07, 0x60}};
const GUID ID_MAKER = {0x589b103f, 0x6bbc, 0x5df5, {0xa9, 0x91, 0x02, 0xe2, 0x8b, 0x3b, 0x66, 0xd5}};
const GUID ID_CURSOR = {0x2c39ae40, 0x7d2e, 0x5044, {0x80, 0x4e, 0x8b, 0x67, 0x99, 0xd4, 0xcf, 0x9e}};
const GUID ID_BORDER = {0xf2cdd966, 0x22ae, 0x5ea1, {0x95, 0x96, 0x3a, 0x28, 0x93, 0x44, 0xc3, 0xbe}};
const GUID ID_ACCESS = {0xa9b3d012, 0x3df2, 0x4ee3, {0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1}};
const GUID ID_CLOSE = {0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e}};

class Modern {
	ComPtr<IInspectable> device;
	ComPtr<Item32> item;
	ComPtr<Pool> pool;
	ComPtr<Session> session;
	Size32 size = {};
	Tex tex;

public:
	uint64_t mark = 0; // la de la última imagen

private:
	static void close(IUnknown *u)
	{
		ComPtr<Closable> c;
		if (u && SUCCEEDED(u->QueryInterface(ID_CLOSE, reinterpret_cast<void **>(c.GetAddressOf()))))
			c->Close();
	}

public:
	~Modern() { close(session.Get()), close(pool.Get()); }
	/// Vacío si este Windows no puede.
	static std::unique_ptr<Modern> open(HWND window, HMONITOR monitor, bool cursor)
	{
		static HMODULE base = LoadLibraryW(L"combase.dll"), d3d = LoadLibraryW(L"d3d11.dll");
		static auto init = reinterpret_cast<HRESULT(WINAPI *)(int)>(GetProcAddress(base, "RoInitialize"));
		static auto factory = reinterpret_cast<HRESULT(WINAPI *)(HSTRING, REFIID, void **)>(GetProcAddress(base, "RoGetActivationFactory"));
		static auto make = reinterpret_cast<HRESULT(WINAPI *)(const wchar_t *, UINT32, HSTRING *)>(GetProcAddress(base, "WindowsCreateString"));
		static auto drop = reinterpret_cast<HRESULT(WINAPI *)(HSTRING)>(GetProcAddress(base, "WindowsDeleteString"));
		static auto wrap = reinterpret_cast<HRESULT(WINAPI *)(IDXGIDevice *, IInspectable **)>(GetProcAddress(d3d, "CreateDirect3D11DeviceFromDXGIDevice"));
		if (!init || !factory || !make || !drop || !wrap)
			return nullptr;
		init(1);
		auto get = [](const wchar_t *name, const GUID &id, void **out) {
			HSTRING s = nullptr;
			make(name, UINT32(wcslen(name)), &s);
			HRESULT r = factory(s, id, out);
			drop(s);
			return r;
		};
		auto m = std::make_unique<Modern>();
		ComPtr<Interop> interop;
		ComPtr<PoolMaker> maker;
		ComPtr<IDXGIDevice> dxgi;
		HRESULT r = get(L"Windows.Graphics.Capture.GraphicsCaptureItem", ID_INTEROP, reinterpret_cast<void **>(interop.GetAddressOf()));
		if (SUCCEEDED(r))
			r = get(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool", ID_MAKER, reinterpret_cast<void **>(maker.GetAddressOf()));
		if (SUCCEEDED(r))
			r = window ? interop->CreateForWindow(window, ID_ITEM, reinterpret_cast<void **>(m->item.GetAddressOf())) : interop->CreateForMonitor(monitor, ID_ITEM, reinterpret_cast<void **>(m->item.GetAddressOf()));
		if (SUCCEEDED(r))
			r = m->item->get_Size(&m->size);
		if (SUCCEEDED(r))
			r = static_cast<ID3D11Device *>(gpu().device())->QueryInterface(IID_PPV_ARGS(&dxgi));
		if (SUCCEEDED(r))
			r = wrap(dxgi.Get(), &m->device);
		if (SUCCEEDED(r))
			r = maker->CreateFreeThreaded(m->device.Get(), 87, 2, m->size, m->pool.GetAddressOf());
		if (SUCCEEDED(r))
			r = m->pool->CreateCaptureSession(m->item.Get(), m->session.GetAddressOf());
		if (SUCCEEDED(r)) {
			ComPtr<Switch> s;
			if (SUCCEEDED(m->session->QueryInterface(ID_CURSOR, reinterpret_cast<void **>(s.GetAddressOf()))))
				s->put(cursor);
			s = nullptr;
			if (SUCCEEDED(m->session->QueryInterface(ID_BORDER, reinterpret_cast<void **>(s.GetAddressOf()))))
				s->put(false); // sin el borde amarillo, donde Windows lo permite
			r = m->session->StartCapture();
		}
		if (SUCCEEDED(r))
			return m;
		static bool told = false;
		if (!told)
			note(Level::info, "La captura moderna de Windows no está disponible (0x%08lx). Uso los otros métodos.", r);
		told = true;
		return nullptr;
	}
	Tex take()
	{
		ComPtr<Snap> last, s;
		while (SUCCEEDED(pool->TryGetNextFrame(s.ReleaseAndGetAddressOf())) && s)
			last = s;
		if (!last)
			return tex;
		mark = new_mark();
		ComPtr<IInspectable> surface;
		ComPtr<Access> access;
		ComPtr<ID3D11Texture2D> t;
		Size32 now = size;
		last->get_ContentSize(&now);
		if (SUCCEEDED(last->get_Surface(&surface)) && SUCCEEDED(surface->QueryInterface(ID_ACCESS, reinterpret_cast<void **>(access.GetAddressOf()))) && SUCCEEDED(access->GetInterface(IID_PPV_ARGS(&t)))) {
			D3D11_TEXTURE2D_DESC d;
			t->GetDesc(&d);
			int w = std::clamp(int(now.w), 1, int(d.Width)), h = std::clamp(int(now.h), 1, int(d.Height));
			if (!tex || tex->w != w || tex->h != h)
				tex = gpu().create(w, h, Format::bgra, false);
			ComPtr<ID3D11DeviceContext> ctx;
			static_cast<ID3D11Device *>(gpu().device())->GetImmediateContext(&ctx);
			D3D11_BOX b = {0, 0, 0, UINT(w), UINT(h), 1};
			if (tex)
				ctx->CopySubresourceRegion(raw(tex), 0, 0, 0, 0, t.Get(), 0, &b);
		}
		close(last.Get());
		if ((now.w != size.w || now.h != size.h) && now.w > 0 && now.h > 0) {
			size = now;
			pool->Recreate(device.Get(), 87, 2, size);
		}
		return tex;
	}
};

// ---- Ventana dibujada aparte, para cuando no hay nada mejor
class Printed {
	/// Lo comparten el hilo y la fuente. Así cerrar la fuente no espera al hilo: una ventana trabada no detiene el video.
	struct Side {
		HWND window;
		std::mutex lock;
		std::atomic<bool> stop{false};
		std::vector<uint8_t> image;
		int w = 0, h = 0;
		bool fresh = false;
	};
	std::shared_ptr<Side> side;
	Tex tex;
	/// Si Windows no tiene la imagen de la ventana, la entrega toda en negro.
	static bool empty(const uint8_t *bits, int W, int H)
	{
		for (int y = 1; y < 24; y++)
			for (int x = 1; x < 24; x++) {
				const uint8_t *c = bits + (size_t(H) * size_t(y) / 24 * size_t(W) + size_t(W) * size_t(x) / 24) * 4;
				if (c[0] | c[1] | c[2])
					return false;
			}
		return true;
	}
	static void run(std::shared_ptr<Side> me)
	{
		name_thread("ventana");
		HWND window = me->window;
		HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
		HBITMAP map = nullptr;
		HGDIOBJ old = nullptr;
		uint8_t *bits = nullptr;
		int W = 0, H = 0;
		while (!me->stop && IsWindow(window)) {
			uint64_t t = now_ns();
			RECT r;
			if (!IsIconic(window) && GetWindowRect(window, &r) && r.right > r.left && r.bottom > r.top) {
				if (r.right - r.left != W || r.bottom - r.top != H) {
					W = r.right - r.left, H = r.bottom - r.top;
					if (map)
						SelectObject(dc, old), DeleteObject(map);
					BITMAPINFO f = {};
					f.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
					map = CreateDIBSection(dc, &f, DIB_RGB_COLORS, reinterpret_cast<void **>(&bits), nullptr, 0);
					if (!map)
						break;
					old = SelectObject(dc, map);
				}
				if (PrintWindow(window, dc, 2 /* PW_RENDERFULLCONTENT */)) {
					GdiFlush();
					if (!empty(bits, W, H)) {
						std::lock_guard g(me->lock);
						me->image.assign(bits, bits + size_t(W) * size_t(H) * 4);
						me->w = W, me->h = H, me->fresh = true;
					}
				}
			}
			// Al grabar o transmitir, como mucho 30 por segundo y un tercio del tiempo de un núcleo. Pedirle la imagen a un juego
			// también lo frena a él: si solo se mira la vista previa, o se está moviendo algo en ella, bastan 10.
			uint64_t took = now_ns() - t;
			bool calm = !any_output() || editing();
			sleep_until(t + std::max<uint64_t>(calm ? SEC / 10 : SEC / 30, took * (calm ? 8 : 3)));
		}
		if (map)
			SelectObject(dc, old), DeleteObject(map);
		DeleteDC(dc);
		ReleaseDC(nullptr, screen);
	}

public:
	explicit Printed(HWND w) : side(std::make_shared<Side>())
	{
		side->window = w;
		std::thread(run, side).detach();
	}
	~Printed() { side->stop = true; }
	uint64_t mark = 0; // la de la última imagen
	Tex take()
	{
		std::lock_guard g(side->lock);
		if (side->fresh) {
			side->fresh = false, mark = new_mark();
			if (!tex || tex->w != side->w || tex->h != side->h)
				tex = gpu().create(side->w, side->h, Format::bgra, false, side->image.data(), side->w * 4);
			else
				gpu().update(*tex, side->image.data(), side->w * 4);
		}
		return tex;
	}
};

// ---- Buscar ventanas. Se guardan como «título:clase:programa», igual que OBS.
Str escape(Str s)
{
	Str o;
	for (char c : s)
		o += c == '#' ? "#22" : c == ':' ? "#3A" : Str(1, c);
	return o;
}
struct Win {
	HWND id;
	Str title, klass, exe;
};
/// El nombre de un programa, sacado de la lista del sistema. No se abre el proceso: a los juegos con antitrampas no se les pide nada.
Str program_of(DWORD pid)
{
	static std::mutex lock;
	static std::map<DWORD, Str> all;
	static uint64_t read = 0;
	std::lock_guard<std::mutex> g(lock);
	uint64_t now = now_ns();
	if (!read || now - read > 5 * SEC || (!all.count(pid) && now - read > SEC / 4)) {
		read = now;
		HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		if (list != INVALID_HANDLE_VALUE) {
			all.clear();
			PROCESSENTRY32W p = {};
			p.dwSize = sizeof p;
			for (BOOL ok = Process32FirstW(list, &p); ok; ok = Process32NextW(list, &p))
				all[p.th32ProcessID] = narrow(p.szExeFile);
			CloseHandle(list);
		}
	}
	auto it = all.find(pid);
	return it == all.end() ? Str() : it->second;
}
Win describe(HWND h)
{
	wchar_t t[512] = L"", k[256] = L"";
	// Pide el título al sistema: una ventana trabada no contesta.
	InternalGetWindowText(h, t, 512);
	GetClassNameW(h, k, 256);
	DWORD pid = 0;
	GetWindowThreadProcessId(h, &pid);
	return {h, narrow(t), narrow(k), program_of(pid)};
}
bool worth(HWND h)
{
	RECT r;
	int cloaked = 0;
	DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
	LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE), st = GetWindowLongPtrW(h, GWL_STYLE);
	return IsWindowVisible(h) && !cloaked && !(ex & WS_EX_TOOLWINDOW) && !(st & WS_CHILD) && GetClientRect(h, &r) && (IsIconic(h) || (r.right > 0 && r.bottom > 0));
}
std::vector<Win> windows()
{
	std::vector<HWND> ids;
	EnumWindows([](HWND h, LPARAM to) -> BOOL {
		DWORD pid = 0;
		GetWindowThreadProcessId(h, &pid);
		if (pid != GetCurrentProcessId() && worth(h))
			reinterpret_cast<std::vector<HWND> *>(to)->push_back(h);
		return TRUE;
	}, LPARAM(&ids));
	std::vector<Win> out;
	for (HWND h : ids)
		if (Win w = describe(h); !w.title.empty() && !w.exe.empty())
			out.push_back(std::move(w));
	return out;
}
/// El nombre del programa de FiveM y RedM lleva la edición del juego y cambia con el servidor: «FiveM_b3258_GTAProcess.exe».
Str same_program(Str s)
{
	for (char &c : s)
		c = char(tolower(uint8_t(c)));
	if (s.rfind("fivem_b", 0) == 0 || s.rfind("redm_b", 0) == 0) {
		size_t at = s.find("_b"), end = at + 2;
		while (end < s.size() && isdigit(uint8_t(s[end])))
			end++;
		if (end > at + 2)
			s.erase(at, end - at);
	}
	return s;
}
/// La propia app: la ventana es un programa aparte del que la abre.
bool ours(const Str &exe)
{
	return !_stricmp(exe.c_str(), "noras-broadcaster.exe") || !_stricmp(exe.c_str(), "nora-ventana.exe");
}
}
HWND find_window(const Str &value, int priority)
{
	Str part[3];
	size_t at = 0;
	for (Str &p : part) {
		size_t end = value.find(':', at);
		p = value.substr(at, end == Str::npos ? end : end - at);
		if (end == Str::npos)
			break;
		at = end + 1;
	}
	if (part[2].empty())
		return nullptr;
	HWND best = nullptr;
	int most = 0;
	for (const Win &w : windows()) {
		bool title = escape(w.title) == part[0], klass = escape(w.klass) == part[1], exe = same_program(escape(w.exe)) == same_program(part[2]);
		bool ok = exe && (priority == 1 ? title : priority == 0 ? title || klass : true);
		int s = ok ? 1 + title * 4 + klass * 2 : 0;
		if (s > most)
			most = s, best = w.id;
	}
	return best;
}
json window_options(bool game)
{
	json o = json::array();
	for (const Win &w : windows())
		if (!game || !ours(w.exe))
			o.push_back(form::option("[" + w.exe + "]: " + w.title, escape(w.title) + ":" + escape(w.klass) + ":" + escape(w.exe)));
	return o;
}
json priorities()
{
	return json::array({form::option("El título de la ventana debe coincidir", 1), form::option("Coincidir con el título, de lo contrario buscar ventana del mismo tipo", 0), form::option("Coincidir con el título, de lo contrario buscar ventana del mismo ejecutable", 2)});
}
namespace {
/// Si es un juego o programa que ocupa toda una pantalla.
bool fills(HWND h)
{
	if (!h || !worth(h) || h == GetShellWindow())
		return false;
	// Una ventana maximizada también tapa la pantalla si ahí no hay barra de tareas, pero no es un juego.
	if (IsZoomed(h) && (GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
		return false;
	RECT r;
	MONITORINFO m = {};
	m.cbSize = sizeof m;
	if (!GetWindowRect(h, &r) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m) || r.left > m.rcMonitor.left || r.top > m.rcMonitor.top || r.right < m.rcMonitor.right || r.bottom < m.rcMonitor.bottom)
		return false;
	Win w = describe(h);
	if (ours(w.exe))
		return false;
	for (const char *no : {"explorer.exe", "SearchHost.exe", "LockApp.exe", "ShellExperienceHost.exe"})
		if (!_stricmp(w.exe.c_str(), no))
			return false;
	return true;
}
/// El juego que está al frente. `behind`: si al frente no hay uno, el primero que se vea detrás, para que al agregar la
/// captura desde Nora el juego ya abierto aparezca sin tener que volver a él.
HWND fullscreen_window(bool behind)
{
	HWND h = GetForegroundWindow();
	if (fills(h))
		return h;
	if (!behind)
		return nullptr;
	h = nullptr;
	EnumWindows([](HWND w, LPARAM found) -> BOOL {
		// Los contadores y avisos que otros programas ponen encima también tapan la pantalla, pero son capas transparentes.
		if ((GetWindowLongPtrW(w, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)) || !fills(w))
			return TRUE;
		*reinterpret_cast<HWND *>(found) = w;
		return FALSE;
	}, reinterpret_cast<LPARAM>(&h));
	return h;
}

/// Si hay otra ventana encima de ese pedazo del escritorio. Las capas que dejan pasar los clics (contadores, avisos) no cuentan.
bool covered(HWND h, const RECT &area)
{
	for (HWND w = GetWindow(h, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
		RECT r, both;
		if (!IsWindowVisible(w) || IsIconic(w) || !GetWindowRect(w, &r) || !IntersectRect(&both, &r, &area) || (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TRANSPARENT))
			continue;
		DWORD cloaked = 0;
		DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
		if (!cloaked)
			return true;
	}
	return false;
}

/// Lo mismo, preguntando qué ventana hay en varios puntos. El menú Inicio, la barra que sale con él y los avisos
/// de Windows viven en una capa aparte que la lista de ventanas de arriba no muestra.
/// `few`: solo los lugares donde salen los avisos, la barra y lo que se abre al centro.
bool overlaid(HWND h, const RECT &area, bool few = false)
{
	DWORD owner = 0;
	GetWindowThreadProcessId(h, &owner);
	if (few) {
		const float at[][2] = {{0.97f, 0.96f}, {0.9f, 0.93f}, {0.85f, 0.86f}, {0.95f, 0.8f}, {0.5f, 0.99f}, {0.03f, 0.98f}, {0.03f, 0.03f}, {0.5f, 0.03f}, {0.97f, 0.03f}, {0.9f, 0.12f}, {0.5f, 0.5f}, {0.5f, 0.85f}};
		for (auto &q : at) {
			HWND w = WindowFromPoint({area.left + LONG(float(area.right - area.left) * q[0]), area.top + LONG(float(area.bottom - area.top) * q[1])});
			DWORD other = 0;
			if (w && w != h && (GetWindowThreadProcessId(w, &other), other != owner)) {
				static std::set<Str> told;
				wchar_t name[128] = {};
				GetClassNameW(w, name, 128);
				if (Str n = narrow(name); told.size() < 20 && told.insert(n).second)
					note(Level::info, "Encima del juego hay otra ventana (%s): no sale en el video.", n.c_str());
				return true;
			}
		}
		return false;
	}
	const int X = 16, Y = 12;
	for (int y = 0; y < Y; y++)
		for (int x = 0; x < X; x++) {
			// Las orillas también cuentan: la barra de Windows mide unos 40 puntos.
			POINT p = {area.left + 8 + (area.right - area.left - 17) * x / (X - 1), area.top + 8 + (area.bottom - area.top - 17) * y / (Y - 1)};
			HWND w = WindowFromPoint(p);
			DWORD other = 0;
			if (w && w != h && (GetWindowThreadProcessId(w, &other), other != owner))
				return true;
		}
	return false;
}

// ---- Fuentes
/// Recorta y pone el puntero solo cuando hace falta: lo normal es entregar la copia tal cual.
class Cropped : public Source {
protected:
	Pointer pointer;
	Tex cut, with, vivid;
	uint64_t cut_mark = 0, with_mark = 0, vivid_mark = 0;
	/// `mark`: la de la imagen entera.
	Shot finish(const Tex &t, uint64_t mark, RECT part, bool cursor, int x, int y, HMONITOR shown_on)
	{
		if (!t)
			return {};
		part.left = std::clamp<LONG>(part.left, 0, t->w), part.right = std::clamp<LONG>(part.right, part.left, t->w);
		part.top = std::clamp<LONG>(part.top, 0, t->h), part.bottom = std::clamp<LONG>(part.bottom, part.top, t->h);
		int W = part.right - part.left, H = part.bottom - part.top;
		if (W < 1 || H < 1)
			return {};
		Tex use = t;
		if (W != t->w || H != t->h) {
			for (LONG v : {part.left, part.top, LONG(W), LONG(H)})
				mark = mark * 1000003 + uint64_t(v);
			bool same = cut && cut->w == W && cut->h == H;
			if (!same)
				cut = gpu().create(W, H, Format::bgra, true);
			if (!same || mark != cut_mark) {
				cut_mark = mark;
				gpu().target(*cut);
				paint(*t, Quad::rect(0, 0, float(W), float(H), float(part.left) / float(t->w), float(part.top) / float(t->h), float(part.right) / float(t->w), float(part.bottom) / float(t->h)), Blend::none, Scaling::point, 1, true, false);
			}
			use = cut;
		}
		if (cursor && Pointer::inside(x + part.left, y + part.top, W, H)) {
			for (uint64_t v : {pointer.where(), uint64_t(int64_t(x)), uint64_t(int64_t(y)), uint64_t(1)})
				mark = mark * 1000003 + v;
			bool same = with && with->w == W && with->h == H;
			if (!same)
				with = gpu().create(W, H, Format::bgra, true);
			if (!same || mark != with_mark) {
				with_mark = mark;
				pointer.draw(*with, *use, x + part.left, y + part.top);
			}
			use = with;
		}
		Look look = flag(settings, "monitor_color", true) ? look_of(shown_on) : Look{};
		if (!look.plain()) {
			mark = mark * 1000003 + uint64_t(look.vivid * 1000);
			if (look.curved)
				for (float v : look.curve)
					mark = mark * 1000003 + uint64_t(v * 65535);
			bool same = vivid && vivid->w == W && vivid->h == H;
			if (!same)
				vivid = gpu().create(W, H, Format::bgra, true);
			if (vivid && (!same || mark != vivid_mark)) {
				vivid_mark = mark;
				Draw d{look.curved ? look_paint : vivid_paint, {use.get()}, Quad::rect(0, 0, float(W), float(H))};
				d.p[0] = look.vivid;
				std::copy(look.curve.begin(), look.curve.end(), d.p.begin() + 4);
				d.blend = Blend::none, d.smooth = false, d.linear = false;
				gpu().target(*vivid);
				gpu().draw(d);
			}
			if (vivid)
				use = vivid;
		} else
			vivid = nullptr;
		w = W, h = H;
		return {use, true, mark};
	}
};

class Screen : public Cropped {
	std::shared_ptr<Duplicate> dup;
	std::unique_ptr<Modern> modern;
	Monitor at{};
	uint64_t looked = 0;
	Str mark;
	void find()
	{
		mark = monitors_mark();
		Str want = text(settings, "monitor_id");
		auto all = monitors();
		const Monitor *m = nullptr;
		for (const Monitor &x : all)
			if (x.id == want || (!m && x.main))
				m = &x;
		if (!m)
			return;
		bool same = at.handle == m->handle;
		at = *m;
		w = at.at.right - at.at.left, h = at.at.bottom - at.at.top;
		if (!same)
			dup = nullptr, modern = nullptr;
	}
	void update() override { dup = nullptr, modern = nullptr, at = {}, find(); }
	void shown(bool on) override
	{
		// Sin nadie mirando, Windows no tiene que copiar nada.
		if (!on)
			dup = nullptr, modern = nullptr;
	}
	Shot shoot(uint64_t now) override
	{
		if (now - looked > SEC) {
			looked = now;
			if (monitors_mark() != mark)
				find(); // cambió la resolución o se conectó otra pantalla
		}
		if (!at.handle)
			return {};
		bool cursor = flag(settings, "capture_cursor", true);
		if (whole(settings, "method") == 2 && !modern && !dup)
			modern = Modern::open(nullptr, at.handle, cursor);
		if (modern)
			{
			Tex t = modern->take();
			return finish(t, modern->mark, {0, 0, 1 << 20, 1 << 20}, false, 0, 0, at.handle);
		}
		if (!dup)
			dup = duplicate_of(at.handle);
		Tex t = dup->take(now);
		return finish(t, dup->mark, {0, 0, 1 << 20, 1 << 20}, cursor, at.at.left, at.at.top, at.handle);
	}
};

/// Ventana o juego: la busca, elige cómo tomarla y la vuelve a buscar si se cierra.
class WindowSource : public Cropped {
	HWND target = nullptr;
	std::unique_ptr<Modern> modern;
	std::unique_ptr<Printed> printed;
	std::shared_ptr<Duplicate> dup;
	HMONITOR on = nullptr;
	uint64_t looked = 0, tested = 0, hidden = 0, away = 0, peeked = 0;
	bool no_modern = false, over = false;
	uint64_t opened = 0; // cuándo empezó la captura moderna, hasta que entrega algo
	/// Mirar todas las ventanas y programas toma varios milisegundos: se hace en otro hilo y el dibujo recoge la respuesta.
	struct Seek {
		std::atomic<bool> busy{false};
		std::atomic<HWND> found{nullptr};
	};
	std::shared_ptr<Seek> seek = std::make_shared<Seek>();
	Shot last;
	/// Si en ese pedazo del escritorio se ve solo el juego.
	bool alone(const RECT &area, uint64_t now)
	{
		// Mientras se juega se miran pocos puntos, treinta veces por segundo: preguntar por toda la imagen en cada cuadro son miles
		// de preguntas a Windows. El menú Inicio y la barra se llevan el foco: ahí sí se mira todo, y un momento más al volver,
		// porque tardan en irse. Los contadores que dejan pasar los clics no cuentan.
		if (GetForegroundWindow() != target)
			away = now;
		else if (!away || now - away > SEC) {
			if (now - peeked > SEC / 30)
				peeked = now, over = overlaid(target, area, true);
			return !over;
		}
		if (now - tested > SEC / 30)
			tested = now, over = overlaid(target, area);
		return !over && (away != now || !covered(target, area));
	}
	bool game() const { return kind == "game_capture"; }
	void drop() { modern = nullptr, printed = nullptr, dup = nullptr, on = nullptr; }
	void update() override { drop(), target = nullptr, looked = 0, no_modern = false, last = {}, seek = std::make_shared<Seek>(); }
	void shown(bool v) override
	{
		if (!v)
			drop();
	}
	void find()
	{
		Str mode = text(settings, "capture_mode", "any_fullscreen");
		if (seek->busy.exchange(true))
			return;
		std::thread([s = seek, one = !game() || mode == "window", window = text(settings, "window"), priority = whole(settings, "priority", 2), behind = !target] {
			if (HWND h = one ? find_window(window, priority) : fullscreen_window(behind))
				s->found = h;
			s->busy = false;
		}).detach();
	}
	/// Lo que encontró la última búsqueda.
	void follow()
	{
		if (HWND h = seek->found.exchange(nullptr); h && h != target && IsWindow(h))
			drop(), target = h, no_modern = false, last = {};
	}
	Shot shoot(uint64_t now) override
	{
		if (target && !IsWindow(target))
			drop(), target = nullptr, last = {};
		// El modo automático sigue al juego que esté al frente.
		if ((!target || (game() && text(settings, "capture_mode", "any_fullscreen") != "window" && GetForegroundWindow() != target)) && now - looked > SEC / 2)
			looked = now, find();
		follow();
		if (!target)
			return {};
		if (IsIconic(target))
			return last; // minimizado, el juego no dibuja nada
		bool cursor = flag(settings, game() ? "capture_cursor" : "cursor", true) && GetForegroundWindow() == target;
		RECT outer, inner;
		POINT o = {0, 0};
		if (FAILED(DwmGetWindowAttribute(target, DWMWA_EXTENDED_FRAME_BOUNDS, &outer, sizeof outer)))
			GetWindowRect(target, &outer);
		GetClientRect(target, &inner);
		ClientToScreen(target, &o);
		RECT client = {o.x, o.y, o.x + inner.right, o.y + inner.bottom};
		bool only = game() || flag(settings, "client_area", true);
		RECT want = only ? client : outer;
		int method = game() ? 0 : whole(settings, "method");
		if (method != 1 && !modern && !no_modern) {
			modern = Modern::open(target, nullptr, flag(settings, game() ? "capture_cursor" : "cursor", true));
			no_modern = !modern, opened = now;
		}
		// Hay juegos que la aceptan y nunca entregan una imagen: se pasa a la pantalla.
		if (modern && method == 0 && opened && now - opened > 2 * SEC) {
			note(Level::info, "La captura moderna no entrega imagen de «%s». Uso los otros métodos.", name.c_str());
			modern = nullptr, no_modern = true, opened = 0;
		}
		if (modern) {
			OffsetRect(&want, -outer.left, -outer.top);
			Tex t = modern->take();
			if (t)
				opened = 0;
			Shot s = finish(t, modern->mark, want, false, 0, 0, MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST));
			return s ? last = s : last;
		}
		// Un juego a la vista se toma de la pantalla, sin costo para él. Con otra ventana encima no: se vería lo ajeno.
		if (game() && alone(want, now)) {
			printed = nullptr, hidden = 0;
			RECT place = want;
			HMONITOR m = MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST);
			if (!dup || m != on)
				dup = duplicate_of(m), on = m;
			MONITORINFO i = {};
			i.cbSize = sizeof i;
			GetMonitorInfoW(m, &i);
			OffsetRect(&want, -i.rcMonitor.left, -i.rcMonitor.top);
			Tex t = dup->take(now);
			// La imagen puede ser de un instante después de mirar: si algo se puso encima, no se usa.
			tested = 0;
			if (!alone(place, now))
				return last;
			Shot s = finish(t, dup->mark, want, cursor, i.rcMonitor.left, i.rcMonitor.top, m);
			return s ? last = s : last;
		}
		// Tapado, Windows entrega la imagen de esa ventana sola: el juego sigue y nunca se ve lo de encima.
		if (!hidden)
			hidden = now;
		if (now - hidden > 3 * SEC)
			dup = nullptr; // abrirla otra vez cuesta: por un aviso corto no se suelta
		if (!printed)
			printed = std::make_unique<Printed>(target);
		GetWindowRect(target, &outer);
		OffsetRect(&want, -outer.left, -outer.top);
		Tex t = printed->take();
		Shot s = finish(t, printed->mark, want, cursor, outer.left, outer.top, MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST));
		return s ? last = s : last;
	}
};

json monitor_options()
{
	json o = json::array();
	for (const Monitor &m : monitors())
		o.push_back(form::option(m.name + ": " + std::to_string(m.at.right - m.at.left) + "x" + std::to_string(m.at.bottom - m.at.top) + " @ " + std::to_string(m.at.left) + "," + std::to_string(m.at.top) + (m.main ? " (Monitor primario)" : ""), m.id));
	return o;
}
Register screen({"monitor_capture", "monitor_capture", "Captura de pantalla", true, false, false, {{"method", 0}, {"monitor_id", "DUMMY"}, {"capture_cursor", true}, {"force_sdr", false}, {"monitor_color", true}},
	[](const json &, Source *) {
		return json::array({form::choice("method", "Método de captura", json::array({form::option("Automático", 0), form::option("Moderno (WGC)", 2), form::option("Legado (DXGI)", 1)}), "entero"), form::choice("monitor_id", "Pantalla", monitor_options()),
			form::toggle("capture_cursor", "Captura de Cursor"), form::toggle("monitor_color", "Igualar el color que puse en NVIDIA")});
	},
	maker<Screen>()});
Register window({"window_capture", "window_capture", "Captura de ventana", true, false, false, {{"method", 0}, {"cursor", true}, {"client_area", true}, {"priority", 2}, {"window", ""}, {"monitor_color", true}},
	[](const json &, Source *) {
		return json::array({form::choice("window", "Ventana", window_options()), form::choice("method", "Método de captura", json::array({form::option("Automático", 0), form::option("Moderno (WGC)", 2), form::option("Legado", 1)}), "entero"),
			form::choice("priority", "Prioridad de captura de ventana", priorities(), "entero"), form::toggle("cursor", "Captura de Cursor"), form::toggle("client_area", "Área del cliente"), form::toggle("monitor_color", "Igualar el color que puse en NVIDIA")});
	},
	maker<WindowSource>()});
Register game({"game_capture", "game_capture", "Captura de juego", true, false, false, {{"capture_mode", "any_fullscreen"}, {"priority", 2}, {"capture_cursor", true}, {"window", ""}, {"monitor_color", true}},
	[](const json &s, Source *) {
		json f = json::array({form::choice("capture_mode", "Modo", json::array({form::option("Capturar cualquier aplicación de pantalla completa", "any_fullscreen"), form::option("Capturar ventana específica", "window")}))});
		if (text(s, "capture_mode") == "window")
			f.push_back(form::choice("window", "Ventana", window_options(true))), f.push_back(form::choice("priority", "Prioridad de captura de ventana", priorities(), "entero"));
		f.push_back(form::toggle("capture_cursor", "Captura de Cursor")), f.push_back(form::toggle("monitor_color", "Igualar el color que puse en NVIDIA"));
		return f;
	},
	maker<WindowSource>()});
}
#endif
