// Vistas previas dibujadas por la tarjeta gráfica dentro de la ventana de la app.
// El motor solo dibuja y avisa del ratón. Qué se mueve y cómo lo decide la interfaz.
#include "motor.h"
#include <graphics/graphics.h>
#include <graphics/matrix4.h>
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
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/cursorfont.h>
#include <obs-nix-platform.h>
#include <poll.h>
#include <unistd.h>
#undef None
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
	obs_display_t *display = nullptr;
	std::mutex lock;
	std::vector<Line> lines; // en píxeles del lienzo
	uint32_t cw = 0, ch = 0;
	OBSSource scene_source;
	OBSCanvas from;
	bool main = false;
	float scale = 1, left = 0, top = 0;
	Str cursor;
};
static std::map<Str, std::unique_ptr<View>> views;
static std::mutex jobs_lock;
static std::deque<std::function<void()>> jobs;
static std::atomic<bool> alive{true};
std::atomic<uint64_t> previews_drawn{0};

// ---- Ritmo de las vistas previas. La salida del directo no depende de esto.
/// Cada cuántos cuadros se dibuja: 1 = todos, 2 = la mitad, 0 = ninguno porque nadie la ve.
static std::atomic<int> pace{1};
static std::atomic<uint64_t> touched{0};
/// Modo juego: con otro programa al frente la vista previa baja a unos 10 cuadros por segundo.
std::atomic<bool> gaming{false};
static std::mutex displays_lock;
static std::set<obs_display_t *> displays;
static void set_display(obs_display_t *d, bool on)
{
	std::lock_guard<std::mutex> l(displays_lock);
	on ? (void)displays.insert(d) : (void)displays.erase(d);
	obs_display_set_enabled(d, on);
}
static void on_tick(void *, float)
{
	static unsigned n = 0;
	int p = pace;
	bool due = p && ++n % p == 0;
	std::lock_guard<std::mutex> l(displays_lock);
	for (obs_display_t *d : displays)
		obs_display_set_enabled(d, due);
}

static void draw_line(const Line &l, float scale)
{
	float dx = l.x2 - l.x1, dy = l.y2 - l.y1, len = std::sqrt(dx * dx + dy * dy), t = l.width / scale;
	if (len <= 0)
		return;
	vec4 color;
	vec4_from_rgba(&color, l.color);
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &color);
	gs_matrix_push();
	gs_matrix_translate3f(l.x1, l.y1, 0);
	gs_matrix_rotaa4f(0, 0, 1, std::atan2(dy, dx));
	gs_matrix_translate3f(0, -t / 2, 0);
	gs_matrix_scale3f(len, t, 1);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(nullptr, 0, 1, 1);
	gs_matrix_pop();
}

static void draw(void *param, uint32_t cx, uint32_t cy)
{
	auto *v = static_cast<View *>(param);
	std::lock_guard<std::mutex> l(v->lock);
	if (!v->cw || !v->ch || !cx || !cy)
		return;
	previews_drawn++;
	float aw = std::max(1.f, (float)cx - 2.f * v->pad), ah = std::max(1.f, (float)cy - 2.f * v->pad);
	float k = std::min(aw / v->cw, ah / v->ch), w = v->cw * k, h = v->ch * k, x = (cx - w) / 2, y = (cy - h) / 2;
	v->scale = k, v->left = x, v->top = y;
	gs_viewport_push();
	gs_projection_push();
	gs_set_viewport((int)x, (int)y, (int)w, (int)h);
	gs_ortho(0, (float)v->cw, 0, (float)v->ch, -100, 100);
	if (v->scene_source) {
		vec4 black;
		vec4_set(&black, 0, 0, 0, 1);
		gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
		gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &black);
		while (gs_effect_loop(solid, "Solid"))
			gs_draw_sprite(nullptr, 0, v->cw, v->ch);
		obs_source_video_render(v->scene_source);
	} else if (v->main)
		obs_render_main_texture_src_color_only();
	else if (v->from)
		obs_render_canvas_texture_src_color_only(v->from);
	// Las líneas pueden salir del lienzo.
	gs_set_viewport(0, 0, (int)cx, (int)cy);
	gs_ortho(-x / k, (cx - x) / k, -y / k, (cy - y) / k, -100, 100);
	for (const Line &i : v->lines)
		draw_line(i, k);
	gs_projection_pop();
	gs_viewport_pop();
}

static void mouse(View *v, const char *what, int px, int py, int button, bool shift, bool ctrl, bool alt, int wheel = 0)
{
	touched = os_gettime_ns();
	float k, l, t;
	{
		std::lock_guard<std::mutex> g(v->lock);
		k = v->scale, l = v->left, t = v->top;
	}
	if (k <= 0)
		return;
	event("raton", [&](obs_data_t *d) {
		obs_data_set_string(d, "vista", v->id.c_str());
		obs_data_set_string(d, "que", what);
		obs_data_set_double(d, "x", (px - l) / k);
		obs_data_set_double(d, "y", (py - t) / k);
		obs_data_set_double(d, "k", k);
		// Dentro de la ventana de la app, para abrir menús ahí.
		obs_data_set_int(d, "px", px + v->x);
		obs_data_set_int(d, "py", py + v->y);
		obs_data_set_int(d, "boton", button);
		obs_data_set_bool(d, "shift", shift);
		obs_data_set_bool(d, "ctrl", ctrl);
		obs_data_set_bool(d, "alt", alt);
		if (wheel)
			obs_data_set_int(d, "rueda", wheel);
	});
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
			uint64_t now = os_gettime_ns();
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
static void fill(gs_window &w, View *v)
{
	w.hwnd = (void *)(uintptr_t)v->window;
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
static void fill(gs_window &w, View *v)
{
	w.id = (uint32_t)v->window;
	w.display = obs_get_nix_platform_display();
}
#endif

/// Ajusta el ritmo según quién mira.
static void set_pace(int p)
{
	// Mientras se edita, siempre fluida.
	if (p > 1 && os_gettime_ns() - touched < 2000000000)
		p = 1;
	pace = p > 1 && gaming ? 6 : p;
}

/// 0 si no se ve ninguna, 1 si la app está al frente, 2 si se ve detrás de otro programa.
#ifdef _WIN32
static std::atomic<int> seen{1};
static void look_now()
{
	int best = 0;
	HWND front = GetForegroundWindow();
	for (auto &[_, v] : views) {
		HWND root = GetAncestor((HWND)(uintptr_t)v->parent, GA_ROOT), h = (HWND)(uintptr_t)v->window;
		if (!v->shown || IsIconic(root) || !IsWindowVisible(root))
			continue;
		if (front == root || GetWindow(front, GW_OWNER) == root) {
			best = 1;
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
	seen = views.empty() ? 1 : best;
	set_pace(seen);
}
#else
static std::atomic<int> seen{1};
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
	seen = views.empty() ? 1 : best;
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
	if (v->display) {
		set_display(v->display, false);
		obs_display_remove_draw_callback(v->display, draw, v);
		obs_display_destroy(v->display);
	}
	if (v->scene_source)
		obs_source_dec_showing(v->scene_source);
	close_window(v);
}

void set_view(obs_data_t *in)
{
	while (!ready)
		os_sleep_ms(1);
	touched = os_gettime_ns();
	Str id = text(in, "vista", "principal"), canvas = text(in, "lienzo"), scene = text(in, "escena");
	if (flag(in, "cerrar"))
		return post([id] {
			if (auto v = views.find(id); v != views.end()) {
				drop(v->second.get());
				views.erase(v);
			}
		});
	Canvas &c = canvas_of(canvas);
	OBSSource source;
	if (auto s = world.scenes.find(scene); s != world.scenes.end())
		source = obs_scene_get_source(s->second.scene);
	OBSCanvas from = c.canvas.Get();
	std::vector<Line> lines;
	each(in, "lineas", [&](obs_data_t *l) {
		lines.push_back({(float)num(l, "x1"), (float)num(l, "y1"), (float)num(l, "x2"), (float)num(l, "y2"), (float)num(l, "g", 2), (uint32_t)num(l, "c", 4283097110.0)});
	});
	struct New {
		uint64_t parent;
		int x, y, w, h, pad;
		bool shown, main, placed;
		uint32_t cw, ch;
		Str cursor;
	} n = {(uint64_t)obs_data_get_int(in, "ventana"), (int)num(in, "x"), (int)num(in, "y"), (int)num(in, "w"), (int)num(in, "h"), (int)num(in, "margen"), flag(in, "on", true), c.main,
	       obs_data_has_user_value(in, "w"), c.width, c.height, text(in, "cursor")};
	post([=, lines = std::move(lines)]() mutable {
		auto &v = views[id];
		if (!v) {
			if (!n.placed) {
				views.erase(id);
				return;
			}
			v = std::make_unique<View>();
			v->id = id;
		}
		if (n.placed) {
			bool fresh = !v->window || v->parent != n.parent;
			if (fresh && v->window) {
				if (v->display) {
					set_display(v->display, false);
					obs_display_remove_draw_callback(v->display, draw, v.get());
					obs_display_destroy(v->display);
					v->display = nullptr;
				}
				close_window(v.get());
			}
			bool sized = v->w != n.w || v->h != n.h;
			v->parent = n.parent, v->x = n.x, v->y = n.y, v->w = n.w, v->h = n.h, v->shown = n.shown && n.w > 1 && n.h > 1;
			v->pad = n.pad;
			if (fresh)
				open_window(v.get());
			move_window(v.get());
			if (v->shown && !v->display && v->window) {
				gs_init_data g = {};
				g.cx = n.w, g.cy = n.h;
				g.format = GS_BGRA;
				g.zsformat = GS_ZS_NONE;
				fill(g.window, v.get());
				v->display = obs_display_create(&g, 0xFF0A0D0B);
				obs_display_add_draw_callback(v->display, draw, v.get());
			} else if (v->display && sized)
				obs_display_resize(v->display, n.w, n.h);
			// Escondida no se dibuja.
			if (v->display)
				set_display(v->display, v->shown);
		}
		if (v->cursor != n.cursor) {
			v->cursor = n.cursor;
#ifndef _WIN32
			move_window(v.get());
#endif
		}
		OBSSource old;
		{
			std::lock_guard<std::mutex> l(v->lock);
			old = v->scene_source;
			v->canvas = canvas, v->scene = scene, v->main = n.main, v->from = from, v->scene_source = source;
			v->cw = n.cw, v->ch = n.ch;
			v->lines = std::move(lines);
		}
		if (old != source) {
			if (source)
				obs_source_inc_showing(source);
			if (old)
				obs_source_dec_showing(old);
		}
	});
}

/// Pide mirar si alguien puede ver las vistas previas y ajusta su ritmo. Devuelve si alguna se veía la última vez.
/// Al cambiar la ventana del frente se mira enseguida; esto cubre lo demás.
bool watch_previews()
{
	while (!ready)
		os_sleep_ms(1);
	post(look_now);
	return seen > 0;
}
bool previews_seen()
{
	return seen > 0;
}
void start_previews()
{
	obs_add_tick_callback(on_tick, nullptr);
}

void drop_views()
{
	obs_remove_tick_callback(on_tick, nullptr);
	while (!ready)
		os_sleep_ms(1);
	std::atomic<bool> ended{false};
	post([&] {
		for (auto &[_, v] : views)
			drop(v.get());
		views.clear();
		ended = true;
	});
	while (!ended)
		os_sleep_ms(1);
}
void stop_windows()
{
	alive = false;
	post([] {});
}

/// Guarda el lienzo tal como se ve. Escribe los píxeles y la app los convierte en PNG.
void screenshot(obs_data_t *in)
{
	Canvas &c = canvas_of(text(in, "lienzo"));
	Str path = text(in, "archivo");
	obs_enter_graphics();
	gs_texrender_t *r = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	gs_stagesurf_t *s = gs_stagesurface_create(c.width, c.height, GS_BGRA);
	bool ok = false;
	if (gs_texrender_begin(r, c.width, c.height)) {
		gs_ortho(0, (float)c.width, 0, (float)c.height, -100, 100);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		c.main ? obs_render_main_texture_src_color_only() : obs_render_canvas_texture_src_color_only(c.canvas);
		gs_blend_state_pop();
		gs_texrender_end(r);
		gs_stage_texture(s, gs_texrender_get_texture(r));
		uint8_t *data;
		uint32_t stride;
		if (gs_stagesurface_map(s, &data, &stride)) {
			// Con <fstream> y no con os_fopen: en Windows libobs usa otra biblioteca de C.
			std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
			for (uint32_t y = 0; y < c.height; y++)
				f.write((const char *)data + y * stride, 4 * c.width);
			f.close();
			ok = f.good();
			gs_stagesurface_unmap(s);
		}
	}
	gs_stagesurface_destroy(s);
	gs_texrender_destroy(r);
	obs_leave_graphics();
	if (!ok)
		throw Problem{"No pude guardar la captura."};
}
