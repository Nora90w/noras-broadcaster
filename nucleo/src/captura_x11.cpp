// Pantalla y ventanas en X11.
#ifndef _WIN32
// Antes que x11.h, que quita los nombres de X11 que chocan con los nuestros.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrandr.h>
#include "x11.h"
#include "nucleo.h"
#include <algorithm>
#include <sys/ipc.h>
#include <sys/shm.h>

Display *x_display()
{
	static Display *d = [] {
		// Una ventana se puede cerrar mientras se captura: no es motivo para terminar.
		XSetErrorHandler([](Display *, XErrorEvent *) { return 0; });
		return XOpenDisplay(nullptr);
	}();
	return d;
}
namespace {
/// Memoria compartida con el servidor gráfico, para copiar sin pasar por la conexión.
struct Shared {
	Display *d;
	XShmSegmentInfo info = {};
	XImage *image = nullptr;
	int w, h;
	Shared(Display *d, int w, int h) : d(d), w(w), h(h)
	{
		int s = DefaultScreen(d);
		image = XShmCreateImage(d, DefaultVisual(d, s), unsigned(DefaultDepth(d, s)), ZPixmap, nullptr, &info, unsigned(w), unsigned(h));
		if (!image)
			return;
		info.shmid = shmget(IPC_PRIVATE, size_t(image->bytes_per_line) * size_t(h), IPC_CREAT | 0600);
		info.shmaddr = image->data = static_cast<char *>(shmat(info.shmid, nullptr, 0));
		info.readOnly = False;
		XShmAttach(d, &info);
		XSync(d, False);
		shmctl(info.shmid, IPC_RMID, nullptr); // se borra sola al cerrarse
	}
	~Shared()
	{
		if (!image)
			return;
		XShmDetach(d, &info);
		image->data = nullptr;
		XDestroyImage(image);
		shmdt(info.shmaddr);
	}
	bool grab(Drawable from, int x, int y) { return image && image->bits_per_pixel == 32 && XShmGetImage(d, from, image, x, y, AllPlanes); }
};
struct Pointer {
	Tex tex;
	unsigned long serial = 0;
	/// Dibuja el puntero. `x`, `y`: esquina de lo capturado dentro de la pantalla.
	void draw(Display *d, int x, int y)
	{
		XFixesCursorImage *c = XFixesGetCursorImage(d);
		if (!c)
			return;
		if (!tex || serial != c->cursor_serial) {
			std::vector<uint32_t> p(size_t(c->width) * c->height);
			for (size_t i = 0; i < p.size(); i++)
				p[i] = uint32_t(c->pixels[i]);
			tex = gpu().create(c->width, c->height, Format::bgra, false, p.data(), c->width * 4);
			serial = c->cursor_serial;
		}
		paint(*tex, Quad::rect(float(c->x - c->xhot - x), float(c->y - c->yhot - y), float(c->width), float(c->height)), Blend::normal, Scaling::point);
		XFree(c);
	}
};
struct Area {
	int x, y, w, h;
	Str name;
};
std::vector<Area> monitors(Display *d)
{
	std::vector<Area> out;
	int n = 0;
	if (XRRMonitorInfo *m = XRRGetMonitors(d, DefaultRootWindow(d), True, &n)) {
		for (int i = 0; i < n; i++) {
			char *s = XGetAtomName(d, m[i].name);
			out.push_back({m[i].x, m[i].y, m[i].width, m[i].height, s ? s : ""});
			if (s)
				XFree(s);
		}
		XRRFreeMonitors(m);
	}
	if (out.empty())
		out.push_back({0, 0, DisplayWidth(d, DefaultScreen(d)), DisplayHeight(d, DefaultScreen(d)), "Pantalla"});
	return out;
}

/// Lo común: imagen que cambia cada cuadro, recortada y con puntero.
class XSource : public Source {
protected:
	Display *d = nullptr;
	std::unique_ptr<Shared> shared;
	Tex raw, image;
	Pointer pointer;
	int cut[4] = {}; // arriba, izquierda, derecha, abajo
public:
	~XSource() override
	{
		shared.reset();
		if (d)
			XCloseDisplay(d);
	}
protected:
	void read_cuts()
	{
		const char *k[] = {"cut_top", "cut_left", "cut_right", "cut_bot"};
		for (int i = 0; i < 4; i++)
			cut[i] = std::max(0, whole(settings, k[i]));
	}
	Shot take(Drawable from, int x, int y, int W, int H, bool cursor, int root_x, int root_y)
	{
		if (W < 1 || H < 1)
			return {};
		if (!shared || shared->w != W || shared->h != H)
			shared = std::make_unique<Shared>(d, W, H), raw = image = nullptr;
		if (!shared->grab(from, x, y))
			return {image ? image : raw, true};
		int stride = shared->image->bytes_per_line;
		if (raw)
			gpu().update(*raw, shared->image->data, stride);
		else
			raw = gpu().create(W, H, Format::bgra, false, shared->image->data, stride);
		w = W, h = H;
		if (!cursor)
			return {raw, true};
		if (!image)
			image = gpu().create(W, H, Format::bgra, true);
		gpu().target(*image);
		paint(*raw, Quad::rect(0, 0, float(W), float(H)), Blend::none, Scaling::point, 1, true);
		pointer.draw(d, root_x, root_y);
		return {image, true};
	}
};

class Screen : public XSource {
	Area area{};
	void update() override
	{
		if (!d)
			d = XOpenDisplay(nullptr);
		read_cuts();
		auto all = monitors(d);
		area = all[size_t(std::clamp(whole(settings, "screen"), 0, int(all.size()) - 1))];
		w = std::max(1, area.w - cut[1] - cut[2]), h = std::max(1, area.h - cut[0] - cut[3]);
	}
	Shot shoot(uint64_t) override
	{
		int x = area.x + cut[1], y = area.y + cut[0];
		return take(DefaultRootWindow(d), x, y, area.w - cut[1] - cut[2], area.h - cut[0] - cut[3], flag(settings, "show_cursor", true), x, y);
	}
};

Str property(Display *d, Window w, Atom a)
{
	Atom type;
	int format;
	unsigned long n = 0, rest;
	unsigned char *data = nullptr;
	XGetWindowProperty(d, w, a, 0, 1024, False, AnyPropertyType, &type, &format, &n, &rest, &data);
	Str s = data && format == 8 ? Str(reinterpret_cast<char *>(data), n) : "";
	if (data)
		XFree(data);
	return s;
}
struct Win {
	Window id;
	Str name, klass;
};
std::vector<Win> windows(Display *d)
{
	std::vector<Win> out;
	Atom type;
	int format;
	unsigned long n = 0, rest;
	unsigned char *data = nullptr;
	XGetWindowProperty(d, DefaultRootWindow(d), XInternAtom(d, "_NET_CLIENT_LIST", False), 0, 4096, False, XA_WINDOW, &type, &format, &n, &rest, &data);
	std::vector<Window> ids;
	if (data && format == 32)
		ids.assign(reinterpret_cast<Window *>(data), reinterpret_cast<Window *>(data) + n);
	if (data)
		XFree(data);
	if (ids.empty()) {
		// Sin gestor de ventanas, valen las que cuelgan de la raíz.
		Window root, up, *kids = nullptr;
		unsigned count = 0;
		if (XQueryTree(d, DefaultRootWindow(d), &root, &up, &kids, &count) && kids) {
			for (unsigned i = 0; i < count; i++) {
				XWindowAttributes a;
				if (XGetWindowAttributes(d, kids[i], &a) && a.map_state == IsViewable && a.c_class == InputOutput)
					ids.push_back(kids[i]);
			}
			XFree(kids);
		}
	}
	for (Window w : ids) {
		Str name = property(d, w, XInternAtom(d, "_NET_WM_NAME", False)), k = property(d, w, XA_WM_CLASS);
		if (name.empty())
			name = property(d, w, XA_WM_NAME);
		if (name.empty())
			continue;
		out.push_back({w, name, k.c_str()});
	}
	return out;
}
class WindowSource : public XSource {
	Window target = 0;
	Pixmap pixmap = 0;
	int ww = 0, wh = 0;
	uint64_t looked = 0;
	void update() override
	{
		if (!d)
			d = XOpenDisplay(nullptr);
		read_cuts();
		release();
		looked = 0;
	}
public:
	~WindowSource() override
	{
		if (d)
			release();
	}
private:
	void release()
	{
		if (pixmap)
			XFreePixmap(d, pixmap);
		if (target)
			XCompositeUnredirectWindow(d, target, CompositeRedirectAutomatic);
		pixmap = 0, target = 0;
	}
	void find()
	{
		// «id\r\nnombre\r\nclase», como lo guarda OBS.
		Str v = text(settings, "capture_window"), part[3];
		size_t at = 0;
		for (Str &p : part) {
			size_t end = v.find("\r\n", at);
			p = v.substr(at, end == Str::npos ? end : end - at);
			if (end == Str::npos)
				break;
			at = end + 2;
		}
		if (v.empty())
			return;
		Window best = 0;
		int score = 0;
		for (const Win &w : windows(d)) {
			int s = (std::to_string(w.id) == part[0] ? 1 : 0) + (w.name == part[1] ? 2 : 0) + (w.klass == part[2] ? 2 : 0);
			// El número de ventana solo no alcanza: otro programa puede tener el mismo.
			if (s > score && s >= 2)
				score = s, best = w.id;
		}
		if (!best)
			return;
		target = best;
		XCompositeRedirectWindow(d, target, CompositeRedirectAutomatic);
		ww = wh = 0;
	}
	Shot shoot(uint64_t now) override
	{
		XWindowAttributes a;
		if (target && !XGetWindowAttributes(d, target, &a))
			release();
		if (!target) {
			if (now - looked < SEC)
				return {image ? image : raw, true};
			looked = now;
			find();
			if (!target || !XGetWindowAttributes(d, target, &a))
				return {};
		}
		if (a.map_state != IsViewable)
			return {image ? image : raw, true};
		if (!pixmap || ww != a.width || wh != a.height) {
			if (pixmap)
				XFreePixmap(d, pixmap);
			pixmap = XCompositeNameWindowPixmap(d, target);
			ww = a.width, wh = a.height;
		}
		int rx = 0, ry = 0;
		Window child;
		XTranslateCoordinates(d, target, DefaultRootWindow(d), 0, 0, &rx, &ry, &child);
		int b = a.border_width;
		return take(pixmap, b + cut[1], b + cut[0], ww - cut[1] - cut[2], wh - cut[0] - cut[3], flag(settings, "show_cursor", true), rx + cut[1], ry + cut[0]);
	}
};
json cuts()
{
	return json::array({form::whole("cut_top", "Recortar arriba", 0, 4096), form::whole("cut_left", "Recortar a la izquierda", 0, 4096), form::whole("cut_right", "Recortar a la derecha", 0, 4096),
		form::whole("cut_bot", "Recortar abajo", 0, 4096)});
}
const json CUTS = {{"cut_top", 0}, {"cut_left", 0}, {"cut_right", 0}, {"cut_bot", 0}, {"show_cursor", true}};
json with(json a, const json &b)
{
	a.update(b);
	return a;
}
Register screen({"xshm_input_v2", "xshm_input", "Pantalla (X11)", true, false, false, with(CUTS, {{"screen", 0}}),
	[](const json &, Source *) {
		json o = json::array();
		int n = 0;
		for (const Area &a : monitors(x_display()))
			o.push_back(form::option(a.name + " (" + std::to_string(a.w) + "×" + std::to_string(a.h) + ")", n++));
		json f = json::array({form::choice("screen", "Pantalla", o, "entero"), form::toggle("show_cursor", "Capturar el puntero")});
		for (auto &c : cuts())
			f.push_back(c);
		return f;
	},
	maker<Screen>()});
Register window({"xcomposite_input", "xcomposite_input", "Ventana (X11)", true, false, false, with(CUTS, {{"capture_window", ""}}),
	[](const json &, Source *) {
		json o = json::array();
		for (const Win &w : windows(x_display()))
			o.push_back(form::option(w.name, std::to_string(w.id) + "\r\n" + w.name + "\r\n" + w.klass));
		json f = json::array({form::choice("capture_window", "Ventana", o), form::toggle("show_cursor", "Capturar el puntero")});
		for (auto &c : cuts())
			f.push_back(c);
		return f;
	},
	maker<WindowSource>()});
}
#endif
