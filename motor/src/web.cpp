// Fuente «nora_web»: un pedazo de la única ventana web de la app.
// Todos los enlaces, alertas y widgets viven en una sola página, que aquí se llama hoja.
// Se copian solo los que se ven en la escena, y más despacio cuando nada cambia.
#include "motor.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <set>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xcomposite.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#undef None
#endif

static const char *EFFECT = R"(
uniform float4x4 ViewProj;
uniform texture2d hoja;
uniform float2 desde;
uniform float2 tamano;
uniform float salto;
sampler_state suave { Filter = Linear; AddressU = Clamp; AddressV = Clamp; };
sampler_state exacto { Filter = Point; AddressU = Clamp; AddressV = Clamp; };
struct V { float4 pos : POSITION; float2 uv : TEXCOORD0; };
V vs(V i) { V o; o.pos = mul(float4(i.pos.xyz, 1.0), ViewProj); o.uv = desde + i.uv * tamano; return o; }
// Los widgets propios se dibujan dos veces, sobre negro y sobre blanco: la diferencia es la transparencia real.
float4 doble(V i) : TARGET {
	float3 n = hoja.Sample(suave, i.uv).rgb;
	float3 b = hoja.Sample(suave, i.uv + float2(0.0, salto)).rgb;
	float a = saturate(1.0 - max(max(b.r - n.r, b.g - n.g), b.b - n.b));
	return float4(n, a);
}
// Los enlaces ajenos se dibujan una vez: el color #010101 es lo que no se ve.
float4 clave(V i) : TARGET {
	float3 c = hoja.Sample(exacto, i.uv).rgb;
	float a = step(0.0008, max(max(abs(c.r - 0.003922), abs(c.g - 0.003922)), abs(c.b - 0.003922)));
	return float4(c * a, a);
}
technique Doble { pass { vertex_shader = vs(i); pixel_shader = doble(i); } }
technique Clave { pass { vertex_shader = vs(i); pixel_shader = clave(i); } }
)";

/// Un enlace o widget. Guarda solo su parte de la hoja: lo que no se ve en la escena no se compara, no se copia ni se sube a la tarjeta.
struct Piece {
	std::mutex lock;
	uint32_t x = 0, y = 0, w = 100, h = 100, jump = 0;
	std::vector<uint8_t> pixels;
	uint32_t pw = 0, ph = 0; // tamaño de «pixels»
	bool fresh = false;
	std::atomic<uint32_t> width{100}, height{100};
	// Solo desde el hilo gráfico.
	gs_texture_t *texture = nullptr;
	uint32_t tw = 0, th = 0;
};
using PieceRef = std::shared_ptr<Piece>;

static struct {
	std::mutex lock;
	std::condition_variable wake;
	bool hurry = false;
	std::set<PieceRef> shown;
	std::atomic<uint64_t> window{0};
	std::atomic<uint64_t> copied{0};
	// Solo desde el hilo gráfico.
	gs_effect_t *effect = nullptr;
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
static bool take(Piece &p, const uint8_t *all, uint32_t gw, uint32_t gh)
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
uint64_t sheet_copied()
{
	return sheet.copied;
}

static void watch()
{
	Grabber g;
	uint64_t moved = 0;
	while (sheet.alive) {
		uint64_t at = os_gettime_ns(), id = sheet.window;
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
		uint64_t wait = !id || now.empty() ? 200000000 : at - moved < 1000000000 ? 33000000 : 160000000, spent = os_gettime_ns() - at;
		std::unique_lock<std::mutex> l(sheet.lock);
		if (spent < wait)
			sheet.wake.wait_for(l, std::chrono::nanoseconds(wait - spent), [] { return sheet.hurry || !sheet.alive; });
		sheet.hurry = false;
	}
}
static void hurry()
{
	std::lock_guard<std::mutex> l(sheet.lock);
	sheet.hurry = true;
	sheet.wake.notify_one();
}

static void update(void *p, obs_data_t *s)
{
	auto &v = *static_cast<PieceRef *>(p);
	auto size = [&](const char *k, double d) { return (uint32_t)std::clamp(num(s, k, d), 0.0, 16384.0); };
	{
		std::lock_guard<std::mutex> l(v->lock);
		v->x = size("x", 0), v->y = size("y", 0), v->w = size("w", 100), v->h = size("h", 100), v->jump = size("salto", 0);
		v->width = std::max(1u, size("ancho", v->w)), v->height = std::max(1u, size("alto", v->h));
	}
	hurry();
}
static void render(void *p, gs_effect_t *)
{
	auto &v = *static_cast<PieceRef *>(p);
	uint32_t w, h, jump;
	{
		std::lock_guard<std::mutex> l(v->lock);
		w = v->w, h = v->h, jump = v->jump;
		if (v->fresh) {
			if (!v->texture || v->tw != v->pw || v->th != v->ph) {
				gs_texture_destroy(v->texture);
				v->tw = v->pw, v->th = v->ph;
				v->texture = gs_texture_create(v->tw, v->th, GS_BGRX, 1, nullptr, GS_DYNAMIC);
			}
			if (v->texture)
				gs_texture_set_image(v->texture, v->pixels.data(), v->tw * 4, false);
			v->fresh = false;
		}
	}
	// Recién cambiada de tamaño: espera su imagen nueva en vez de mostrar la vieja deformada.
	if (!v->texture || v->tw != w || v->th != h + jump)
		return;
	if (!sheet.effect) {
		char *error = nullptr;
		sheet.effect = gs_effect_create(EFFECT, "nora_web", &error);
		if (error)
			blog(LOG_ERROR, "nora_web: %s", error);
		bfree(error);
		if (!sheet.effect)
			return;
	}
	vec2 from, size;
	vec2_set(&from, 0, 0);
	vec2_set(&size, 1, (float)h / v->th);
	auto param = [](const char *n) { return gs_effect_get_param_by_name(sheet.effect, n); };
	gs_effect_set_texture(param("hoja"), v->texture);
	gs_effect_set_vec2(param("desde"), &from);
	gs_effect_set_vec2(param("tamano"), &size);
	gs_effect_set_float(param("salto"), (float)jump / v->th);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(sheet.effect, jump ? "Doble" : "Clave"))
		gs_draw_sprite(v->texture, 0, v->width, v->height);
	gs_blend_state_pop();
}

void set_sheet(obs_data_t *in)
{
	sheet.window = (uint64_t)obs_data_get_int(in, "ventana");
	if (sheet.window && !sheet.alive.exchange(true))
		sheet.thread = std::thread(watch);
}
void drop_sheet()
{
	if (sheet.alive.exchange(false)) {
		hurry();
		sheet.thread.join();
	}
	obs_enter_graphics();
	gs_effect_destroy(sheet.effect);
	sheet.effect = nullptr;
	obs_leave_graphics();
}
void register_web()
{
	static obs_source_info i = {};
	i.id = "nora_web";
	i.type = OBS_SOURCE_TYPE_INPUT;
	i.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE;
	i.get_name = [](void *) { return "Web"; };
	i.create = [](obs_data_t *s, obs_source_t *) -> void * {
		auto *v = new PieceRef(std::make_shared<Piece>());
		update(v, s);
		return v;
	};
	i.destroy = [](void *p) {
		auto *v = static_cast<PieceRef *>(p);
		{
			std::lock_guard<std::mutex> l(sheet.lock);
			sheet.shown.erase(*v);
		}
		obs_enter_graphics();
		gs_texture_destroy((*v)->texture);
		obs_leave_graphics();
		delete v;
	};
	i.update = update;
	i.video_render = render;
	i.get_width = [](void *p) -> uint32_t { return (*static_cast<PieceRef *>(p))->width; };
	i.get_height = [](void *p) -> uint32_t { return (*static_cast<PieceRef *>(p))->height; };
	i.show = [](void *p) {
		std::lock_guard<std::mutex> l(sheet.lock);
		sheet.shown.insert(*static_cast<PieceRef *>(p));
		sheet.hurry = true;
		sheet.wake.notify_one();
	};
	i.hide = [](void *p) {
		std::lock_guard<std::mutex> l(sheet.lock);
		sheet.shown.erase(*static_cast<PieceRef *>(p));
	};
	obs_register_source(&i);
}
