// Vistas previas dibujadas por la tarjeta gráfica dentro de la ventana de la app.
// El motor solo dibuja y avisa del ratón. Qué se mueve y cómo lo decide la interfaz.
#include "nucleo.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#else
#include "x11.h"
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <poll.h>
#include <unistd.h>
#endif

struct Line {
	float x1, y1, x2, y2, width;
	uint32_t color;
};
struct View {
	Str id, canvas, scene;
	int x = 0, y = 0, w = 0, h = 0, pad = 0;
	bool shown = false;
	uint64_t window = 0, parent = 0;
	std::unique_ptr<Surface> surface;
	std::mutex lock;
	std::vector<Line> lines; // en píxeles del lienzo
	std::atomic<float> scale{1}, left{0}, top{0}; // el ratón las lee sin esperar a que se termine de dibujar
	uint64_t mark = 0, drawn = 0; // lo que muestra, y cuándo se dibujó
	Str cursor;
};
static std::map<Str, std::unique_ptr<View>> views;
static std::mutex jobs_lock;
static std::deque<std::function<void()>> jobs;
static std::atomic<bool> alive{true};
std::atomic<uint64_t> previews_drawn{0};

// ---- Ritmo de las vistas previas. La salida del directo no depende de esto.
/// Cada cuántos cuadros se dibuja: 1 = todos, 2 = la mitad, 0 = ninguno porque nadie la ve.
static std::atomic<int> pace_of_views{1};
static std::atomic<uint64_t> touched{0};
/// Modo juego: con otro programa al frente la vista previa baja a unos 10 cuadros por segundo.
std::atomic<bool> gaming{false};
/// Con esto se dibuja desde el hilo de video, y se crea o borra desde el de ventanas.
static std::mutex views_lock;
static void draw_line(const Line &l, float k, float left, float top)
{
	float x1 = l.x1 * k + left, y1 = l.y1 * k + top, x2 = l.x2 * k + left, y2 = l.y2 * k + top;
	float dx = x2 - x1, dy = y2 - y1, len = std::sqrt(dx * dx + dy * dy);
	if (len <= 0)
		return;
	float nx = -dy / len * l.width / 2, ny = dx / len * l.width / 2;
	Quad q = {{{x1 - nx, y1 - ny}, {x2 - nx, y2 - ny}, {x1 + nx, y1 + ny}, {x2 + nx, y2 + ny}}, {}};
	paint_color(q, color_of(l.color), Blend::normal, false);
}
void draw_views(uint64_t now)
{
	static unsigned n = 0;
	int p = pace_of_views;
	if (!p || ++n % unsigned(p))
		return;
	std::lock_guard<std::mutex> all(views_lock);
	for (auto &[_, v] : views) {
		if (!v->shown || !v->surface)
			continue;
		std::lock_guard<std::mutex> l(v->lock);
		auto c = world.canvases.find(v->canvas);
		if (c == world.canvases.end() || v->w < 2 || v->h < 2)
			continue;
		if (!v->surface->ready())
			continue; // la anterior sigue en camino
		Tex scene = v->scene.empty() ? nullptr : render_scene(v->scene, now);
		const Texture &t = scene ? *scene : render(c->second, now);
		// Si nada cambió no se dibuja. Cada tanto sí, por si el sistema borró la ventana.
		uint64_t mark = scene ? world.scenes[v->scene].mark : c->second.mark;
		if (mark && mark == v->mark && now - v->drawn < SEC / 2)
			continue;
		v->mark = mark, v->drawn = now;
		int cw = c->second.w, ch = c->second.h;
		float aw = std::max(1.f, float(v->w - 2 * v->pad)), ah = std::max(1.f, float(v->h - 2 * v->pad));
		float k = std::min(aw / float(cw), ah / float(ch)), w = float(cw) * k, h = float(ch) * k, x = (float(v->w) - w) / 2, y = (float(v->h) - h) / 2;
		v->scale = k, v->left = x, v->top = y;
		gpu().target(*v->surface, v->w, v->h, {0x0A / 255.f, 0x0D / 255.f, 0x0B / 255.f, 1});
		if (scene)
			paint_color(Quad::rect(x, y, w, h), {0, 0, 0, 1}, Blend::none, false);
		paint(t, Quad::rect(x, y, w, h), scene ? Blend::normal : Blend::none, Scaling::automatic, 1, !scene, false);
		for (const Line &i : v->lines)
			draw_line(i, k, x, y);
		if (v->surface->show())
			previews_drawn++;
		else
			v->mark = 0; // el monitor va atrasado: esta se salta y se intenta en el cuadro que viene
	}
}

static void mouse(View *v, const char *what, int px, int py, int button, bool shift, bool ctrl, bool alt, int wheel = 0)
{
	touched = now_ns();
	float k = v->scale, l = v->left, t = v->top;
	if (k <= 0)
		return;
	json d = {{"vista", v->id}, {"que", what}, {"x", (float(px) - l) / k}, {"y", (float(py) - t) / k}, {"k", k},
		// Dentro de la ventana de la app, para abrir menús ahí.
		{"px", px + v->x}, {"py", py + v->y}, {"boton", button}, {"shift", shift}, {"ctrl", ctrl}, {"alt", alt}};
	if (wheel)
		d["rueda"] = wheel;
	event("raton", d);
}

static void post(std::function<void()> f);

#ifdef _WIN32
static DWORD thread_id = 0;
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
	auto *v = reinterpret_cast<View *>(GetWindowLongPtrW(h, GWLP_USERDATA));
	bool shift = wp & MK_SHIFT, ctrl = wp & MK_CONTROL, alt = GetKeyState(VK_MENU) < 0;
	int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
	if (v)
		switch (m) {
		case WM_LBUTTONDOWN: SetCapture(h); mouse(v, "baja", x, y, 0, shift, ctrl, alt); return 0;
		case WM_RBUTTONDOWN: mouse(v, "baja", x, y, 2, shift, ctrl, alt); return 0;
		case WM_LBUTTONUP: ReleaseCapture(); mouse(v, "sube", x, y, 0, shift, ctrl, alt); return 0;
		case WM_LBUTTONDBLCLK: mouse(v, "doble", x, y, 0, shift, ctrl, alt); return 0;
		case WM_MOUSEMOVE: {
			// Un aviso por cada posición real y a lo sumo cada 8 ms.
			static LPARAM last = 0;
			static uint64_t at = 0;
			uint64_t now = now_ns();
			if (lp == last || now - at < 8000000)
				return 0;
			last = lp, at = now;
			mouse(v, "mueve", x, y, (wp & MK_LBUTTON) ? 0 : -1, shift, ctrl, alt);
			return 0;
		}
		case WM_MOUSEWHEEL: {
			POINT p = {x, y};
			ScreenToClient(h, &p);
			mouse(v, "rueda", p.x, p.y, -1, shift, ctrl, alt, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1);
			return 0;
		}
		case WM_SETCURSOR: {
			static const std::map<Str, LPCWSTR> C = {{"mover", IDC_SIZEALL}, {"nwse", IDC_SIZENWSE}, {"nesw", IDC_SIZENESW}, {"ns", IDC_SIZENS}, {"ew", IDC_SIZEWE}, {"cruz", IDC_CROSS}, {"mano", IDC_HAND}};
			auto c = C.find(v->cursor);
			SetCursor(LoadCursorW(nullptr, c == C.end() ? IDC_ARROW : c->second));
			return TRUE;
		}
		case WM_ERASEBKGND: return 1;
		}
	return DefWindowProcW(h, m, wp, lp);
}
static void post(std::function<void()> f)
{
	{
		std::lock_guard<std::mutex> l(jobs_lock);
		jobs.push_back(std::move(f));
	}
	PostThreadMessageW(thread_id, WM_APP, 0, 0);
}
static void run_jobs();
static void look_now();
static std::atomic<bool> ready{false};
void run_windows()
{
	WNDCLASSW c = {};
	c.lpfnWndProc = proc;
	c.hInstance = GetModuleHandleW(nullptr);
	c.lpszClassName = L"NoraVista";
	c.style = CS_DBLCLKS;
	RegisterClassW(&c);
	MSG m;
	PeekMessageW(&m, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
	thread_id = GetCurrentThreadId();
	// Windows avisa en este mismo hilo cuando otra ventana pasa al frente o una se restaura.
	auto changed = [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { look_now(); };
	HWINEVENTHOOK front = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, changed, 0, 0, WINEVENT_OUTOFCONTEXT);
	HWINEVENTHOOK back = SetWinEventHook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND, nullptr, changed, 0, 0, WINEVENT_OUTOFCONTEXT);
	ready = true;
	while (alive && GetMessageW(&m, nullptr, 0, 0) > 0) {
		if (m.message == WM_APP && !m.hwnd)
			run_jobs();
		else {
			TranslateMessage(&m);
			DispatchMessageW(&m);
		}
	}
	UnhookWinEvent(front);
	UnhookWinEvent(back);
}
static void open_window(View *v)
{
	HWND h = CreateWindowExW(0, L"NoraVista", L"", WS_CHILD | WS_CLIPSIBLINGS, v->x, v->y, std::max(1, v->w), std::max(1, v->h), (HWND)(uintptr_t)v->parent, nullptr, GetModuleHandleW(nullptr), nullptr);
	SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)v);
	v->window = (uint64_t)(uintptr_t)h;
}
static void move_window(View *v)
{
	HWND h = (HWND)(uintptr_t)v->window;
	SetWindowPos(h, HWND_TOP, v->x, v->y, std::max(1, v->w), std::max(1, v->h), SWP_NOACTIVATE | (v->shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}
static void close_window(View *v)
{
	DestroyWindow((HWND)(uintptr_t)v->window);
}
#else
static Display *dpy = nullptr;
static int wake[2] = {-1, -1};
static std::atomic<bool> ready{false};
static void post(std::function<void()> f)
{
	{
		std::lock_guard<std::mutex> l(jobs_lock);
		jobs.push_back(std::move(f));
	}
	if (write(wake[1], "x", 1) < 0) {}
}
static void run_jobs();
static void look_now();
static View *view_at(uint64_t window)
{
	for (auto &[_, v] : views)
		if (v->window == window)
			return v.get();
	return nullptr;
}
void run_windows()
{
	if (pipe(wake)) {}
	// La ventana de la app se puede cerrar antes: no es motivo para terminar.
	XSetErrorHandler([](Display *, XErrorEvent *) { return 0; });
	dpy = XOpenDisplay(nullptr);
	// Avisa cuando otra ventana pasa al frente.
	if (dpy)
		XSelectInput(dpy, DefaultRootWindow(dpy), PropertyChangeMask);
	ready = true;
	Time last = 0;
	while (alive) {
		pollfd p[2] = {{wake[0], POLLIN, 0}, {dpy ? ConnectionNumber(dpy) : -1, POLLIN, 0}};
		if (!dpy || !XPending(dpy))
			poll(p, 2, 1000);
		char b[64];
		if (p[0].revents && read(wake[0], b, sizeof b) > 0)
			run_jobs();
		while (dpy && XPending(dpy)) {
			XEvent e;
			XNextEvent(dpy, &e);
			if (e.type == PropertyNotify) {
				static const Atom ACTIVE = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
				if (e.xproperty.atom == ACTIVE)
					look_now();
				continue;
			}
			while (e.type == MotionNotify && XCheckTypedWindowEvent(dpy, e.xmotion.window, MotionNotify, &e)) {}
			View *v = view_at(e.xany.window);
			if (!v)
				continue;
			unsigned s = e.type == MotionNotify ? e.xmotion.state : e.xbutton.state;
			bool shift = s & ShiftMask, ctrl = s & ControlMask, alt = s & Mod1Mask;
			if (e.type == MotionNotify)
				mouse(v, "mueve", e.xmotion.x, e.xmotion.y, (s & Button1Mask) ? 0 : -1, shift, ctrl, alt);
			else if (e.type == ButtonPress && (e.xbutton.button == 4 || e.xbutton.button == 5))
				mouse(v, "rueda", e.xbutton.x, e.xbutton.y, -1, shift, ctrl, alt, e.xbutton.button == 4 ? 1 : -1);
			else if (e.type == ButtonPress && (e.xbutton.button == 1 || e.xbutton.button == 3)) {
				bool twice = e.xbutton.button == 1 && e.xbutton.time - last < 350;
				last = e.xbutton.button == 1 ? e.xbutton.time : 0;
				mouse(v, twice ? "doble" : "baja", e.xbutton.x, e.xbutton.y, e.xbutton.button - 1, shift, ctrl, alt);
			} else if (e.type == ButtonRelease && e.xbutton.button == 1)
				mouse(v, "sube", e.xbutton.x, e.xbutton.y, 0, shift, ctrl, alt);
		}
	}
	if (dpy)
		XCloseDisplay(dpy);
}
static void open_window(View *v)
{
	if (!dpy)
		return;
	Window parent = v->parent ? (Window)v->parent : DefaultRootWindow(dpy);
	v->window = XCreateSimpleWindow(dpy, parent, v->x, v->y, std::max(1, v->w), std::max(1, v->h), 0, 0, 0);
	XSelectInput(dpy, v->window, ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
	XSync(dpy, False);
}
static void move_window(View *v)
{
	if (!dpy)
		return;
	static const std::map<Str, unsigned> C = {{"mover", XC_fleur}, {"nwse", XC_bottom_right_corner}, {"nesw", XC_bottom_left_corner}, {"ns", XC_sb_v_double_arrow}, {"ew", XC_sb_h_double_arrow}, {"cruz", XC_crosshair}, {"mano", XC_hand2}};
	auto c = C.find(v->cursor);
	XDefineCursor(dpy, v->window, XCreateFontCursor(dpy, c == C.end() ? XC_left_ptr : c->second));
	XMoveResizeWindow(dpy, v->window, v->x, v->y, std::max(1, v->w), std::max(1, v->h));
	v->shown ? XMapRaised(dpy, v->window) : XUnmapWindow(dpy, v->window);
	XSync(dpy, False);
}
static void close_window(View *v)
{
	if (dpy)
		XDestroyWindow(dpy, v->window), XSync(dpy, False);
}
#endif

/// Ajusta el ritmo según quién mira.
static void set_pace(int p)
{
	// Mientras se edita, siempre fluida.
	if (p > 1 && now_ns() - touched < 2000000000)
		p = 1;
	pace_of_views = p > 1 && gaming ? 6 : p;
}

/// 0 si no se ve ninguna, 1 si la app está al frente, 2 si se ve detrás de otro programa.
#ifdef _WIN32
static std::atomic<int> seen{1}, looked{0};
static std::mutex own_lock;
static Box own{};
Box own_window()
{
	std::lock_guard<std::mutex> l(own_lock);
	return own;
}
static void look_now()
{
	int best = 0;
	RECT mine = {};
	HWND front = GetForegroundWindow();
	for (auto &[_, v] : views) {
		HWND root = GetAncestor((HWND)(uintptr_t)v->parent, GA_ROOT), h = (HWND)(uintptr_t)v->window;
		if (!v->shown || IsIconic(root) || !IsWindowVisible(root))
			continue;
		if (front == root || GetWindow(front, GW_OWNER) == root) {
			best = 1;
			GetWindowRect(root, &mine);
			break;
		}
		// Nueve puntos de la vista: si otra ventana los tapa todos, nadie la ve.
		RECT r;
		GetWindowRect(h, &r);
		for (int i = 0; i < 9 && !best; i++) {
			POINT p = {r.left + (r.right - r.left) * (1 + 3 * (i % 3)) / 8, r.top + (r.bottom - r.top) * (1 + 3 * (i / 3)) / 8};
			if (GetAncestor(WindowFromPoint(p), GA_ROOT) == root)
				best = 2;
		}
	}
	// Sin ninguna vista abierta decide la app, con la orden «reposo».
	{
		std::lock_guard<std::mutex> l(own_lock);
		own = {mine.left, mine.top, mine.right, mine.bottom};
	}
	looked = best, seen = views.empty() ? 1 : best;
	set_pace(seen);
}
#else
static std::atomic<int> seen{1}, looked{0};
static void look_now()
{
	if (!dpy)
		return;
	int best = 0;
	Atom type;
	int format;
	unsigned long n = 0, rest;
	unsigned char *data = nullptr;
	XGetWindowProperty(dpy, DefaultRootWindow(dpy), XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False), 0, 1, False, XA_WINDOW, &type, &format, &n, &rest, &data);
	Window front = n && data ? *(Window *)data : 0;
	if (data)
		XFree(data);
	for (auto &[_, v] : views) {
		if (!v->shown)
			continue;
		// Sin gestor de ventanas no se sabe cuál está al frente: se dibuja completa.
		if (!front) {
			best = 1;
			break;
		}
		Window w = (Window)v->window, root = 0, up = 0, *kids = nullptr;
		unsigned count = 0;
		bool mine = false;
		while (w && !mine && XQueryTree(dpy, w, &root, &up, &kids, &count)) {
			if (kids)
				XFree(kids);
			mine = w == front;
			w = up == root ? 0 : up;
		}
		XWindowAttributes a;
		if (mine) {
			best = 1;
			break;
		}
		if (XGetWindowAttributes(dpy, (Window)v->window, &a) && a.map_state == IsViewable)
			best = 2;
	}
	// Sin ninguna vista abierta decide la app, con la orden «reposo».
	looked = best, seen = views.empty() ? 1 : best;
	set_pace(seen);
}
#endif

static void run_jobs()
{
	for (;;) {
		std::function<void()> f;
		{
			std::lock_guard<std::mutex> l(jobs_lock);
			if (jobs.empty())
				return;
			f = std::move(jobs.front());
			jobs.pop_front();
		}
		f();
	}
}

static void drop(View *v)
{
	v->surface.reset();
	close_window(v);
}

void set_view(const json &in)
{
	while (!ready)
		sleep_ms(1);
	touched = now_ns();
	Str id = text(in, "vista", "principal"), canvas = text(in, "lienzo"), scene = text(in, "escena");
	if (flag(in, "cerrar"))
		return post([id] {
			std::unique_lock<std::mutex> g(views_lock);
			if (auto v = views.find(id); v != views.end()) {
				auto gone = std::move(v->second);
				views.erase(v);
				g.unlock();
				drop(gone.get());
			}
		});
	canvas_of(canvas);
	if (!world.scenes.count(scene))
		scene.clear();
	std::vector<Line> lines;
	for (const json &l : list(in, "lineas"))
		lines.push_back({float(num(l, "x1")), float(num(l, "y1")), float(num(l, "x2")), float(num(l, "y2")), float(num(l, "g", 2)), uint32_t(num(l, "c", 4283097110.0))});
	struct New {
		uint64_t parent;
		int x, y, w, h, pad;
		bool shown, placed;
		Str cursor;
	} n = {uint64_t(num(in, "ventana")), whole(in, "x"), whole(in, "y"), whole(in, "w"), whole(in, "h"), whole(in, "margen"), flag(in, "on", true), in.contains("w"), text(in, "cursor")};
	post([=, lines = std::move(lines)]() mutable {
		View *v;
		{
			std::lock_guard<std::mutex> g(views_lock);
			auto &slot = views[id];
			if (!slot) {
				if (!n.placed) {
					views.erase(id);
					return;
				}
				slot = std::make_unique<View>();
				slot->id = id;
			}
			v = slot.get();
		}
		if (n.placed) {
			bool fresh = !v->window || v->parent != n.parent;
			if (fresh && v->window) {
				std::unique_ptr<Surface> old;
				{
					std::lock_guard<std::mutex> g(views_lock);
					old = std::move(v->surface);
				}
				old.reset();
				close_window(v);
			}
			{
				std::lock_guard<std::mutex> l(v->lock);
				v->parent = n.parent, v->mark = 0, v->x = n.x, v->y = n.y, v->w = n.w, v->h = n.h, v->shown = n.shown && n.w > 1 && n.h > 1;
				v->pad = n.pad;
			}
			if (fresh)
				open_window(v);
			move_window(v);
			if (v->shown && !v->surface && v->window) {
				auto s = gpu().surface(v->window, n.w, n.h);
				if (!s)
					note(Level::error, "no pude abrir la vista previa");
				std::lock_guard<std::mutex> g(views_lock);
				v->surface = std::move(s);
			}
			look_now();
		}
		if (v->cursor != n.cursor) {
			v->cursor = n.cursor;
#ifndef _WIN32
			move_window(v);
#endif
		}
		std::lock_guard<std::mutex> l(v->lock);
		v->canvas = canvas, v->scene = scene, v->lines = std::move(lines), v->mark = 0;
	});
}

/// Pide mirar si alguien puede ver las vistas previas y ajusta su ritmo. Devuelve si alguna se veía la última vez.
/// Al cambiar la ventana del frente se mira enseguida; esto cubre lo demás.
bool watch_previews()
{
	while (!ready)
		sleep_ms(1);
	post(look_now);
	return seen > 0;
}
bool editing()
{
	return now_ns() - touched < SEC / 2;
}
bool previews_seen()
{
	return looked > 0;
}
void drop_views()
{
	while (!ready)
		sleep_ms(1);
	std::atomic<bool> ended{false};
	post([&] {
		std::map<Str, std::unique_ptr<View>> gone;
		{
			std::lock_guard<std::mutex> g(views_lock);
			gone.swap(views);
		}
		for (auto &[_, v] : gone)
			drop(v.get());
		ended = true;
	});
	while (!ended)
		sleep_ms(1);
}
void stop_windows()
{
	alive = false;
	post([] {});
}

/// Guarda el lienzo tal como se ve. Escribe los píxeles y la app los convierte en PNG.
void screenshot(const json &in)
{
	Canvas &c = canvas_of(text(in, "lienzo"));
	Str path = text(in, "archivo");
	bool ok = false;
	{
		Using u;
		// Nadie dibuja: hay que hacerlo ahora, y las capturas recién abiertas tardan unos cuadros en dar imagen.
		for (int i = 0; i < 12 && !any_output() && !previews_seen(); i++) {
			world.frame++;
			render(c, now_ns());
			gpu().flush();
			sleep_ms(25);
		}
		// Un cuadro nuevo aunque ya se esté dibujando: así sale lo último que se cambió.
		world.frame++;
		render(c, now_ns());
		auto r = gpu().readback(c.w, c.h, Format::bgra);
		r->copy(*c.image);
		int stride = 0;
		if (const uint8_t *data = r->map(stride)) {
			std::ofstream f(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
			for (int y = 0; y < c.h; y++)
				f.write(reinterpret_cast<const char *>(data) + size_t(y) * size_t(stride), 4 * c.w);
			f.close();
			ok = f.good();
			r->unmap();
		}
	}
	if (!ok)
		throw Problem{"No pude guardar la captura."};
}
