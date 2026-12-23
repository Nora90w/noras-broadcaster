// Fuente «nora_web»: un pedazo de la única ventana web de la app.
// Todos los enlaces y widgets viven en una sola página, que aquí se llama hoja.
// Se copian solo los que se ven en la escena, y más despacio cuando nada cambia.
#ifdef _WIN32
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xcomposite.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include "x11.h"
#endif
#include "nucleo.h"
#include <algorithm>
#include <cstring>

namespace {
// Los widgets propios se dibujan dos veces, sobre negro y sobre blanco: la diferencia es la transparencia real.
// Los enlaces ajenos se dibujan una vez: el color #010101 es lo que no se ve. p[0].x: distancia a la copia en blanco; p[0].y: alto útil.
// La opacidad ya viene multiplicada en valores de pantalla; `paint` la pasa a luz lineal.
Shader sheet_paint{"hoja", R"(
float3 dec(float3 c) { return lerp(c / 12.92, pow(abs((c + 0.055) / 1.055), float3(2.4, 2.4, 2.4)), step(float3(0.04045, 0.04045, 0.04045), c)); }
float3 enc(float3 c) { return lerp(c * 12.92, 1.055 * pow(abs(c), float3(0.416667, 0.416667, 0.416667)) - 0.055, step(float3(0.0031308, 0.0031308, 0.0031308), c)); }
float4 paint(float2 uv) {
	float2 at = float2(uv.x, uv.y * p[0].y);
	float3 n = TEX(0, at).rgb;
	float a;
	if (p[0].x > 0.0) {
		float3 b = TEX(0, at + float2(0.0, p[0].x)).rgb;
		a = saturate(1.0 - max(max(b.r - n.r, b.g - n.g), b.b - n.b));
	} else
		a = step(0.0008, max(max(abs(n.r - 0.003922), abs(n.g - 0.003922)), abs(n.b - 0.003922)));
	float3 c = a > 0.002 ? saturate(n / max(a, 0.002)) : float3(0.0, 0.0, 0.0);
	return float4(enc(dec(c) * a), a);
})", {}};

/// Un enlace o widget. Guarda solo su parte de la hoja.
struct Piece {
	std::mutex lock;
	uint32_t x = 0, y = 0, w = 100, h = 100, jump = 0;
	std::vector<uint8_t> pixels;
	uint32_t pw = 0, ph = 0; // tamaño de «pixels»
	bool fresh = false;
};
using PieceRef = std::shared_ptr<Piece>;
struct {
	std::mutex lock;
	std::condition_variable wake;
	bool hurry = false;
	std::set<PieceRef> shown;
	std::atomic<uint64_t> window{0};
	std::atomic<uint64_t> copied{0};
	std::thread thread;
	std::atomic<bool> alive{false};
} sheet;

/// Copia la ventana a memoria. Devuelve los píxeles BGRA, o nulo si no se pudo.
#ifdef _WIN32
struct Grabber {
	HDC dc = CreateCompatibleDC(nullptr);
	HBITMAP bitmap = nullptr;
	uint8_t *bits = nullptr;
	int w = 0, h = 0;
	const uint8_t *grab(uint64_t id)
	{
		HWND win = (HWND)(uintptr_t)id;
		RECT r;
		if (!GetClientRect(win, &r) || r.right < 2 || r.bottom < 2)
			return nullptr;
		if (r.right != w || r.bottom != h) {
			if (bitmap)
				DeleteObject(bitmap);
			w = r.right, h = r.bottom;
			BITMAPINFO b = {};
			b.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
			bitmap = CreateDIBSection(dc, &b, DIB_RGB_COLORS, (void **)&bits, nullptr, 0);
			SelectObject(dc, bitmap);
		}
		// 2 = PW_RENDERFULLCONTENT: incluye lo que dibuja la tarjeta gráfica.
		return bitmap && PrintWindow(win, dc, PW_CLIENTONLY | 2) ? bits : nullptr;
	}
	~Grabber()
	{
		if (bitmap)
			DeleteObject(bitmap);
		DeleteDC(dc);
	}
};
#else
struct Grabber {
	Display *d = XOpenDisplay(nullptr);
	XImage *image = nullptr;
	XShmSegmentInfo shm = {};
	Window bound = 0;
	Pixmap pixmap = 0;
	int w = 0, h = 0;
	void drop()
	{
		if (image) {
			XShmDetach(d, &shm);
			image->data = nullptr;
			XDestroyImage(image);
			shmdt(shm.shmaddr);
			image = nullptr;
		}
		if (pixmap)
			XFreePixmap(d, pixmap), pixmap = 0;
	}
	const uint8_t *grab(uint64_t id)
	{
		XWindowAttributes a;
		if (!d || !XGetWindowAttributes(d, (Window)id, &a) || a.map_state != IsViewable || a.width < 2)
			return nullptr;
		if (bound != id || a.width != w || a.height != h) {
			drop();
			if (bound != id)
				// Así se puede copiar aunque otra ventana la tape.
				XCompositeRedirectWindow(d, (Window)id, CompositeRedirectAutomatic);
			bound = id, w = a.width, h = a.height;
			pixmap = XCompositeNameWindowPixmap(d, bound);
			image = XShmCreateImage(d, a.visual, a.depth, ZPixmap, nullptr, &shm, w, h);
			if (!image)
				return nullptr;
			shm.shmid = shmget(IPC_PRIVATE, (size_t)image->bytes_per_line * h, IPC_CREAT | 0600);
			shm.shmaddr = image->data = (char *)shmat(shm.shmid, nullptr, 0);
			shm.readOnly = False;
			XShmAttach(d, &shm);
			XSync(d, False);
			shmctl(shm.shmid, IPC_RMID, nullptr);
		}
		return XShmGetImage(d, pixmap, image, 0, 0, AllPlanes) ? (const uint8_t *)image->data : nullptr;
	}
	~Grabber()
	{
		if (d)
			drop(), XCloseDisplay(d);
	}
};
#endif

/// Trae la parte de una pieza si cambió. `all` es la hoja completa, de gw por gh.
bool take(Piece &p, const uint8_t *all, uint32_t gw, uint32_t gh)
{
	uint32_t x, y, w, h, jump;
	{
		std::lock_guard<std::mutex> l(p.lock);
		x = p.x, y = p.y, w = p.w, h = p.h, jump = p.jump;
	}
	uint32_t total = h + jump;
	// Lo que la ventana todavía no alcanza a mostrar queda transparente.
	uint32_t cols = x < gw ? std::min(w, gw - x) : 0, rows = y < gh ? std::min(total, gh - y) : 0;
	if (!w || !total || !cols || !rows)
		return false;
	auto from = [&](uint32_t r) { return all + ((size_t)(y + r) * gw + x) * 4; };
	size_t line = (size_t)w * 4;
	// Este hilo es el único que escribe «pixels»: para comparar no hace falta el cerrojo.
	bool sized = p.pw != w || p.ph != total;
	uint32_t first = 0;
	if (!sized)
		while (first < rows && !memcmp(p.pixels.data() + first * line, from(first), cols * 4))
			first++;
	if (first == rows)
		return false;
	std::lock_guard<std::mutex> l(p.lock);
	if (sized) {
		p.pixels.assign(line * total, jump ? 0 : 1);
		if (jump)
			std::fill(p.pixels.begin() + line * jump, p.pixels.end(), 255);
		p.pw = w, p.ph = total;
	}
	for (uint32_t r = first; r < rows; r++)
		memcpy(p.pixels.data() + r * line, from(r), cols * 4);
	p.fresh = true;
	sheet.copied += (uint64_t)(rows - first) * cols * 4;
	return true;
}

void watch()
{
	Grabber g;
	uint64_t moved = 0;
	while (sheet.alive) {
		uint64_t at = now_ns(), id = sheet.window;
		std::vector<PieceRef> now;
		{
			std::lock_guard<std::mutex> l(sheet.lock);
			now.assign(sheet.shown.begin(), sheet.shown.end());
		}
		bool changed = false;
		if (id && !now.empty())
			if (const uint8_t *p = g.grab(id))
				for (auto &i : now)
					changed |= take(*i, p, g.w, g.h);
		if (changed)
			moved = at;
		// 30 veces por segundo si algo se mueve; 6 si lleva un segundo quieto. Si aparece una pieza, enseguida.
		uint64_t wait = !id || now.empty() ? 200000000 : at - moved < 1000000000 ? 33000000 : 160000000, spent = now_ns() - at;
		std::unique_lock<std::mutex> l(sheet.lock);
		if (spent < wait)
			sheet.wake.wait_for(l, std::chrono::nanoseconds(wait - spent), [] { return sheet.hurry || !sheet.alive; });
		sheet.hurry = false;
	}
}
void hurry()
{
	std::lock_guard<std::mutex> l(sheet.lock);
	sheet.hurry = true;
	sheet.wake.notify_one();
}


class Web : public Source {
	PieceRef piece = std::make_shared<Piece>();
	Tex raw, out;
	uint64_t mark = 0;
	void update() override
	{
		auto size = [&](const char *k, double d) { return uint32_t(std::clamp(num(settings, k, d), 0.0, 16384.0)); };
		{
			std::lock_guard<std::mutex> l(piece->lock);
			piece->x = size("x", 0), piece->y = size("y", 0), piece->w = size("w", 100), piece->h = size("h", 100), piece->jump = size("salto", 0);
			w = int(std::max(1u, size("ancho", piece->w))), h = int(std::max(1u, size("alto", piece->h)));
		}
		hurry();
	}
	void shown(bool on) override
	{
		{
			std::lock_guard<std::mutex> l(sheet.lock);
			on ? (void)sheet.shown.insert(piece) : (void)sheet.shown.erase(piece);
		}
		if (on)
			hurry();
	}
	Shot shoot(uint64_t) override
	{
		uint32_t pw, ph, jump;
		bool fresh = false;
		{
			std::lock_guard<std::mutex> l(piece->lock);
			pw = piece->w, ph = piece->h, jump = piece->jump;
			if (piece->fresh) {
				piece->fresh = false, fresh = true;
				int a = int(piece->pw), b = int(piece->ph);
				if (raw && raw->w == a && raw->h == b)
					gpu().update(*raw, piece->pixels.data(), a * 4);
				else
					raw = gpu().create(a, b, Format::bgra, false, piece->pixels.data(), a * 4);
			}
		}
		// Recién cambiada de tamaño: espera su imagen nueva en vez de mostrar la vieja deformada.
		if (!raw || raw->w != int(pw) || raw->h != int(ph + jump))
			return {};
		if (!out || out->w != w || out->h != h)
			out = gpu().create(w, h, Format::bgra, true), fresh = true;
		if (fresh && out) {
			gpu().target(*out);
			Draw d{sheet_paint, {raw.get()}, Quad::rect(0, 0, float(w), float(h))};
			d.p = {float(jump) / float(raw->h), float(ph) / float(raw->h)};
			d.blend = Blend::none, d.linear = false, d.smooth = jump > 0;
			gpu().draw(d);
			mark = new_mark();
		}
		return {out, false, mark};
	}

public:
	~Web() override
	{
		std::lock_guard<std::mutex> l(sheet.lock);
		sheet.shown.erase(piece);
	}
};
Register web({"nora_web", "nora_web", "Web", true, false, false, json::object(), nullptr, maker<Web>()});
}
uint64_t sheet_copied() { return sheet.copied; }
void set_sheet(const json &in)
{
	sheet.window = uint64_t(num(in, "ventana"));
	if (sheet.window && !sheet.alive.exchange(true))
		sheet.thread = std::thread(watch), sheet.thread.detach();
}
