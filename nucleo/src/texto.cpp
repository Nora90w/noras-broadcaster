// Texto. En Windows lo dibuja GDI+ y en Linux Pango con Cairo; las opciones son las que ya usa cada sistema.
#include "imagenes.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#include <objidl.h>
using std::max;
using std::min;
#include <gdiplus.h>
#else
#include <pango/pangocairo.h>
#endif

namespace {
struct Look {
	Str text, face;
	int size = 256;
	bool bold = false, italic = false, underline = false, strike = false, smooth = true, vertical = false, wrap = false, shadow = false;
	int align = 0, valign = 0; // 0 inicio, 1 centro, 2 final
	uint32_t top = 0xFFFFFFFF, bottom = 0xFFFFFFFF, back = 0, edge = 0; // 0xAABBGGRR
	double turn = 90;
	int border = 0, box_w = 0, box_h = 0;
};
Str read_text(const Str &path)
{
	std::ifstream f(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
	Str s((std::istreambuf_iterator<char>(f)), {});
#ifdef _WIN32
	if (s.size() > 1 && s[0] == '\xff' && s[1] == '\xfe') {
		// El Bloc de notas también guarda en UTF-16.
		auto *w = reinterpret_cast<const wchar_t *>(s.data() + 2);
		int n = int(s.size() / 2 - 1), m = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
		Str u(size_t(m), 0);
		WideCharToMultiByte(CP_UTF8, 0, w, n, u.data(), m, nullptr, nullptr);
		return u;
	}
#endif
	return s.starts_with("\xef\xbb\xbf") ? s.substr(3) : s;
}
void last_lines(Str &s, int n)
{
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
		s.pop_back();
	size_t at = s.size();
	for (; n > 0 && at != Str::npos; n--)
		at = at ? s.rfind('\n', at - 1) : Str::npos;
	if (at != Str::npos)
		s = s.substr(at + 1);
}

#ifdef _WIN32
std::wstring wide(const Str &s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
	std::wstring w(size_t(n), 0);
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
	return w;
}
bool draw_text(const Look &k, int &w, int &h, std::vector<uint8_t> &out)
{
	using namespace Gdiplus;
	static ULONG_PTR token = 0;
	if (!token) {
		GdiplusStartupInput in;
		if (GdiplusStartup(&token, &in, nullptr) != Ok)
			return false;
	}
	// La letra se pide igual que en OBS: por su alto en puntos de pantalla.
	LOGFONTW lf = {};
	lf.lfHeight = k.size, lf.lfWeight = k.bold ? FW_BOLD : FW_DONTCARE, lf.lfItalic = k.italic, lf.lfUnderline = k.underline, lf.lfStrikeOut = k.strike;
	lf.lfQuality = ANTIALIASED_QUALITY, lf.lfCharSet = DEFAULT_CHARSET;
	wcsncpy(lf.lfFaceName, wide(k.face).c_str(), LF_FACESIZE - 1);
	HDC dc = CreateCompatibleDC(nullptr);
	std::unique_ptr<Font> font(new Font(dc, &lf));
	if (font->GetLastStatus() != Ok) {
		wcscpy(lf.lfFaceName, L"Arial");
		font.reset(new Font(dc, &lf));
	}
	DeleteDC(dc);
	if (font->GetLastStatus() != Ok)
		return false;
	std::wstring t = wide(k.text);
	StringFormat f(StringFormat::GenericTypographic());
	UINT flags = StringFormatFlagsNoFitBlackBox | StringFormatFlagsMeasureTrailingSpaces;
	if (k.vertical)
		flags |= StringFormatFlagsDirectionVertical | StringFormatFlagsDirectionRightToLeft;
	if (!k.wrap)
		flags |= StringFormatFlagsNoWrap;
	f.SetFormatFlags(INT(flags));
	f.SetTrimming(StringTrimmingWord);
	const StringAlignment A[] = {StringAlignmentNear, StringAlignmentCenter, StringAlignmentFar};
	f.SetAlignment(A[k.vertical ? k.valign : k.align]);
	f.SetLineAlignment(k.vertical ? A[2 - k.align] : A[k.valign]);
	Bitmap tiny(4, 4, PixelFormat32bppARGB);
	Graphics measure(&tiny);
	measure.SetTextRenderingHint(TextRenderingHintAntiAlias);
	RectF box, limit(0, 0, k.box_w ? REAL(k.box_w) : 32000, k.box_h ? REAL(k.box_h) : 32000);
	int pad = k.border;
	if (k.box_w)
		box = limit;
	else
		measure.MeasureString(t.c_str(), INT(t.size()), font.get(), PointF(0, 0), &f, &box);
	w = std::clamp(int(std::ceil(box.Width)) + (k.box_w ? 0 : pad), 2, 16384), h = std::clamp(int(std::ceil(box.Height)) + (k.box_w ? 0 : pad), 2, 16384);
	w += w & 1, h += h & 1;
	out.assign(size_t(w) * size_t(h) * 4, 0);
	Bitmap image(w, h, w * 4, PixelFormat32bppARGB, out.data());
	Graphics g(&image);
	auto color = [](uint32_t c) { return Gdiplus::Color(BYTE(c >> 24), BYTE(c), BYTE(c >> 8), BYTE(c >> 16)); };
	g.SetTextRenderingHint(k.smooth ? TextRenderingHintAntiAlias : TextRenderingHintSingleBitPerPixel);
	g.SetSmoothingMode(k.smooth ? SmoothingModeAntiAlias : SmoothingModeNone);
	// Un fondo casi transparente mantiene el suavizado de los bordes.
	g.Clear(k.back >> 24 ? color(k.back) : Gdiplus::Color(0, 0, 0, 0));
	RectF area(0, 0, REAL(w), REAL(h));
	LinearGradientBrush brush(area, color(k.top), color(k.bottom), REAL(k.turn), TRUE);
	if (pad > 0) {
		GraphicsPath path;
		FontFamily family;
		font->GetFamily(&family);
		RectF inside(REAL(pad) / 2, REAL(pad) / 2, REAL(w - pad), REAL(h - pad));
		path.AddString(t.c_str(), INT(t.size()), &family, font->GetStyle(), font->GetSize(), inside, &f);
		Pen pen(color(k.edge), REAL(pad));
		pen.SetLineJoin(LineJoinRound);
		g.DrawPath(&pen, &path);
		g.FillPath(&brush, &path);
	} else
		g.DrawString(t.c_str(), INT(t.size()), font.get(), area, &f, &brush);
	g.Flush(FlushIntentionSync);
	premultiply(out.data(), size_t(w) * size_t(h));
	return true;
}
#else
bool draw_text(const Look &k, int &w, int &h, std::vector<uint8_t> &out)
{
	cairo_surface_t *tiny = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);
	cairo_t *c = cairo_create(tiny);
	auto make = [&](cairo_t *on) {
		PangoLayout *l = pango_cairo_create_layout(on);
		PangoFontDescription *f = pango_font_description_from_string(k.face.c_str());
		pango_font_description_set_absolute_size(f, double(k.size) * PANGO_SCALE);
		if (k.bold)
			pango_font_description_set_weight(f, PANGO_WEIGHT_BOLD);
		if (k.italic)
			pango_font_description_set_style(f, PANGO_STYLE_ITALIC);
		pango_layout_set_font_description(l, f);
		pango_font_description_free(f);
		pango_layout_set_text(l, k.text.c_str(), int(k.text.size()));
		PangoAttrList *a = pango_attr_list_new();
		if (k.underline)
			pango_attr_list_insert(a, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
		if (k.strike)
			pango_attr_list_insert(a, pango_attr_strikethrough_new(TRUE));
		pango_layout_set_attributes(l, a);
		pango_attr_list_unref(a);
		pango_layout_set_alignment(l, k.align == 1 ? PANGO_ALIGN_CENTER : k.align == 2 ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
		if (k.box_w > 0 && k.wrap)
			pango_layout_set_width(l, k.box_w * PANGO_SCALE), pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
		cairo_font_options_t *o = cairo_font_options_create();
		cairo_font_options_set_antialias(o, k.smooth ? CAIRO_ANTIALIAS_GRAY : CAIRO_ANTIALIAS_NONE);
		cairo_font_options_set_hint_metrics(o, CAIRO_HINT_METRICS_OFF);
		pango_cairo_context_set_font_options(pango_layout_get_context(l), o);
		cairo_font_options_destroy(o);
		return l;
	};
	PangoLayout *l = make(c);
	int tw, th, pad = k.border + (k.shadow ? 4 : 0);
	pango_layout_get_pixel_size(l, &tw, &th);
	g_object_unref(l);
	cairo_destroy(c);
	cairo_surface_destroy(tiny);
	w = std::clamp((k.box_w > 0 ? k.box_w : tw) + pad * 2, 2, 16384), h = std::clamp(th + pad * 2, 2, 16384);
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	c = cairo_create(s);
	l = make(c);
	auto color = [](uint32_t v, double (&o)[4]) { o[0] = (v & 255) / 255.0, o[1] = (v >> 8 & 255) / 255.0, o[2] = (v >> 16 & 255) / 255.0, o[3] = (v >> 24) / 255.0; };
	double a[4], b[4];
	color(k.back, a);
	cairo_set_source_rgba(c, a[0], a[1], a[2], a[3]);
	cairo_paint(c);
	if (k.shadow) {
		cairo_move_to(c, pad + 4, pad + 4);
		cairo_set_source_rgba(c, 0, 0, 0, 1);
		pango_cairo_show_layout(c, l);
	}
	cairo_move_to(c, pad, pad);
	if (k.border) {
		color(k.edge, a);
		cairo_set_source_rgba(c, a[0], a[1], a[2], a[3]);
		cairo_set_line_width(c, k.border * 2), cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
		pango_cairo_layout_path(c, l);
		cairo_stroke(c);
		cairo_move_to(c, pad, pad);
	}
	color(k.top, a), color(k.bottom, b);
	cairo_pattern_t *p = cairo_pattern_create_linear(0, pad, 0, h - pad);
	cairo_pattern_add_color_stop_rgba(p, 0, a[0], a[1], a[2], a[3]);
	cairo_pattern_add_color_stop_rgba(p, 1, b[0], b[1], b[2], b[3]);
	cairo_set_source(c, p);
	pango_cairo_show_layout(c, l);
	cairo_pattern_destroy(p);
	g_object_unref(l);
	cairo_surface_flush(s);
	out.resize(size_t(w) * size_t(h) * 4);
	const uint8_t *from = cairo_image_surface_get_data(s);
	int stride = cairo_image_surface_get_stride(s);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			// Cairo multiplica por la opacidad en valores de pantalla; aquí se hace en luz lineal.
			const uint8_t *q = from + y * stride + x * 4;
			uint8_t *o = &out[(size_t(y) * size_t(w) + size_t(x)) * 4];
			for (int n = 0; n < 3; n++)
				o[n] = q[3] ? uint8_t(std::min(255, q[n] * 255 / q[3])) : 0;
			o[3] = q[3];
		}
	cairo_destroy(c);
	cairo_surface_destroy(s);
	premultiply(out.data(), size_t(w) * size_t(h));
	return true;
}
#endif

class Text : public Source {
	Tex tex;
	Look look;
	Str file;
	uint64_t looked = 0;
	std::filesystem::file_time_type stamp;
	std::vector<uint8_t> pixels;
	bool fresh = false;
	int pw = 0, ph = 0;
	std::filesystem::path path() const { return std::filesystem::path(std::u8string(file.begin(), file.end())); }
	void update() override
	{
		look = {};
		const json &s = settings, &f = object(s, "font");
		int flags = whole(f, "flags");
		look.face = text(f, "face", "Arial"), look.size = std::clamp(whole(f, "size", 256), 4, 2000);
		look.bold = flags & 1, look.italic = flags & 2, look.underline = flags & 4, look.strike = flags & 8;
		look.smooth = flag(s, "antialiasing", true);
		int lines = 0;
#ifdef _WIN32
		auto alpha = [&](const char *c, const char *o, int def) { return (uint32_t(num(s, c, 0xFFFFFF)) & 0xFFFFFF) | uint32_t(std::clamp(whole(s, o, def), 0, 100) * 255 / 100) << 24; };
		bool from = flag(s, "read_from_file");
		file = from ? text(s, "file") : "";
		look.top = alpha("color", "opacity", 100), look.bottom = flag(s, "gradient") ? alpha("gradient_color", "gradient_opacity", 100) : look.top;
		look.turn = num(s, "gradient_dir", 90);
		look.back = alpha("bk_color", "bk_opacity", 0);
		if (flag(s, "outline"))
			look.edge = alpha("outline_color", "outline_opacity", 100), look.border = std::clamp(whole(s, "outline_size", 2), 0, 100);
		look.vertical = flag(s, "vertical");
		Str a = text(s, "align", "left"), v = text(s, "valign", "top");
		look.align = a == "center" ? 1 : a == "right" ? 2 : 0, look.valign = v == "center" ? 1 : v == "bottom" ? 2 : 0;
		if (flag(s, "extents"))
			look.box_w = std::clamp(whole(s, "extents_cx", 100), 1, 8192), look.box_h = std::clamp(whole(s, "extents_cy", 100), 1, 8192), look.wrap = flag(s, "extents_wrap", true);
		if (flag(s, "chatlog"))
			lines = std::max(1, whole(s, "chatlog_lines", 6));
#else
		bool from = flag(s, "from_file");
		file = from ? text(s, "text_file") : "";
		look.top = uint32_t(num(s, "color1", 0xFFFFFFFF)), look.bottom = uint32_t(num(s, "color2", 0xFFFFFFFF));
		if (Str st = text(f, "style"); !st.empty() && !(flags & 3))
			look.face += " " + st;
		if (flag(s, "outline"))
			look.border = 2, look.edge = 0xFF000000;
		look.shadow = flag(s, "drop_shadow");
		look.box_w = whole(s, "custom_width"), look.wrap = flag(s, "word_wrap");
		if (flag(s, "log_mode") && from)
			lines = std::max(1, whole(s, "log_lines", 6));
#endif
		std::error_code e;
		stamp = std::filesystem::last_write_time(path(), e);
		look.text = from ? read_text(file) : text(s, "text");
		std::erase(look.text, '\r');
		if (lines)
			last_lines(look.text, lines);
		if (int t = whole(s, "transform"))
			change_case(t);
		pixels.clear();
		w = h = 0;
		if (look.text.empty() || !draw_text(look, pw, ph, pixels))
			pixels.clear();
		else
			w = pw, h = ph;
		fresh = true;
	}
	void change_case(int how)
	{
#ifdef _WIN32
		std::wstring t = wide(look.text);
		bool start = true;
		for (wchar_t &c : t) {
			wchar_t was = c;
			if (how == 1 || (how == 3 && start))
				CharUpperBuffW(&c, 1);
			else if (how == 2 || how == 3)
				CharLowerBuffW(&c, 1);
			start = iswspace(was);
		}
		int n = WideCharToMultiByte(CP_UTF8, 0, t.data(), int(t.size()), nullptr, 0, nullptr, nullptr);
		look.text.resize(size_t(n));
		WideCharToMultiByte(CP_UTF8, 0, t.data(), int(t.size()), look.text.data(), n, nullptr, nullptr);
#else
		(void)how;
#endif
	}
	uint64_t mark = 0;
	Shot shoot(uint64_t now) override
	{
		if (!file.empty() && now - looked > SEC) {
			looked = now;
			std::error_code e;
			auto t = std::filesystem::last_write_time(path(), e);
			if (!e && t != stamp)
				update();
		}
		if (fresh) {
			fresh = false;
			if (pixels.empty())
				tex = nullptr;
			else if (tex && tex->w == pw && tex->h == ph)
				gpu().update(*tex, pixels.data(), pw * 4);
			else
				tex = gpu().create(pw, ph, Format::bgra, false, pixels.data(), pw * 4);
			pixels = {}, mark = new_mark();
		}
		return {tex, false, mark};
	}
};
const char *FILES = "Archivos de texto (*.txt);;Todos los archivos (*.*)";
#ifdef _WIN32
json fields(const json &s, Source *)
{
	json f = json::array({form::font("font", "Fuente"), form::toggle("read_from_file", "Leer desde archivo")});
	auto add = [&](std::initializer_list<json> more) {
		for (const json &x : more)
			f.push_back(x);
	};
	auto opts = [](std::initializer_list<std::pair<const char *, json>> l) {
		json o = json::array();
		for (auto &[n, v] : l)
			o.push_back(form::option(n, v));
		return o;
	};
	add({flag(s, "read_from_file") ? form::path("file", "Archivo de texto", FILES) : form::words("text", "Texto", "largo"), form::toggle("antialiasing", "Habilitar Antialiasing"),
		form::choice("transform", "Transformación de Texto", opts({{"Ninguno", 0}, {"Mayúscula", 1}, {"Minúscula", 2}, {"Primera letra en mayúscula", 3}}), "entero"), form::toggle("vertical", "Vertical"), form::color("color", "Color"), form::whole("opacity", "Opacidad", 0, 100, 1, "%", true), form::toggle("gradient", "Degradado")});
	if (flag(s, "gradient"))
		add({form::color("gradient_color", "Color del degradado"), form::whole("gradient_opacity", "Opacidad del degradado", 0, 100, 1, "%", true), form::real("gradient_dir", "Dirección del degradado", 0, 360, 0.1, "°", true)});
	add({form::color("bk_color", "Color del fondo"), form::whole("bk_opacity", "Opacidad del fondo", 0, 100, 1, "%", true), form::choice("align", "Alineamiento", opts({{"Izquierda", "left"}, {"Centrado", "center"}, {"Derecha", "right"}})),
		form::choice("valign", "Alineación vertical", opts({{"Arriba", "top"}, {"Centrado", "center"}, {"Abajo", "bottom"}})), form::toggle("outline", "Contorno")});
	if (flag(s, "outline"))
		add({form::whole("outline_size", "Tamaño del contorno", 1, 20, 1, "", true), form::color("outline_color", "Color del contorno"), form::whole("outline_opacity", "Opacidad del contorno", 0, 100, 1, "%", true)});
	add({form::toggle("chatlog", "Modo chat")});
	if (flag(s, "chatlog"))
		add({form::whole("chatlog_lines", "Líneas del chat", 1, 1000)});
	add({form::toggle("extents", "Usar extensiones de texto personalizado")});
	if (flag(s, "extents"))
		add({form::whole("extents_cx", "Ancho", 32, 8000), form::whole("extents_cy", "Alto", 32, 8000), form::toggle("extents_wrap", "Ajuste de línea")});
	return f;
}
Register text_source({"text_gdiplus_v3", "text_gdiplus", "Texto (GDI+)", true, false, false,
	{{"font", {{"face", "Arial"}, {"size", 256}}}, {"align", "left"}, {"valign", "top"}, {"color", 0xFFFFFF}, {"opacity", 100}, {"gradient_color", 0xFFFFFF}, {"gradient_opacity", 100}, {"gradient_dir", 90.0}, {"bk_color", 0}, {"bk_opacity", 0}, {"outline_size", 2}, {"outline_color", 0xFFFFFF}, {"outline_opacity", 100},
		{"chatlog_lines", 6}, {"extents_wrap", true}, {"extents_cx", 100}, {"extents_cy", 100}, {"transform", 0}, {"antialiasing", true}},
	fields, maker<Text>()});
#else
json fields(const json &s, Source *)
{
	bool file = flag(s, "from_file");
	json f = json::array({form::font("font", "Fuente"), form::choice("from_file", "Modo de entrada de texto", json::array({form::option("Manual", false), form::option("Desde archivo", true)}), "si")});
	f.push_back(file ? form::path("text_file", "Archivo de texto", FILES) : form::words("text", "Texto", "largo"));
	f.push_back(form::toggle("antialiasing", "Habilitar Antialiasing"));
	if (file) {
		f.push_back(form::toggle("log_mode", "Modo de registro de chat"));
		f.push_back(form::whole("log_lines", "Líneas de registro de chat", 1, 1000));
	}
	for (json x : {form::color("color1", "Color 1", true), form::color("color2", "Color 2", true), form::toggle("outline", "Contorno"), form::toggle("drop_shadow", "Texto sombreado"), form::whole("custom_width", "Ancho de texto personalizado", 0, 4096), form::toggle("word_wrap", "Ajuste de línea")})
		f.push_back(x);
	return f;
}
Register text_source({"text_ft2_source_v2", "text_ft2_source", "Texto", true, false, false,
	{{"font", {{"face", "Sans Serif"}, {"size", 256}, {"flags", 0}, {"style", ""}}}, {"antialiasing", true}, {"word_wrap", false}, {"outline", false}, {"drop_shadow", false}, {"log_lines", 6}, {"color1", 0xFFFFFFFF}, {"color2", 0xFFFFFFFF}}, fields, maker<Text>()});
#endif
}
