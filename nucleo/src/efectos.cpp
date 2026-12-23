// Filtros de imagen y transiciones, dibujados en la tarjeta. Los de sonido están en filtros_sonido.cpp.
#include "efectos.h"
#include "imagenes.h"
#include "sonido.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <fstream>

// ---- Programas
// Los filtros trabajan en luz lineal, como los de OBS, para que una escena traída de allí se vea igual.
// `see` separa la opacidad y `done` la vuelve a juntar. `enc` y `dec` pasan a los valores de pantalla y vuelven.
#define TOOLS                                                                                                                     \
	"\nfloat3 enc(float3 c) { return lerp(c * 12.92, 1.055 * pow(abs(c), float3(0.416667, 0.416667, 0.416667)) - 0.055, step(float3(0.0031308, 0.0031308, 0.0031308), c)); }\n" \
	"float3 dec(float3 c) { return lerp(c / 12.92, pow(abs((c + 0.055) / 1.055), float3(2.4, 2.4, 2.4)), step(float3(0.04045, 0.04045, 0.04045), c)); }\n" \
	"float4 see(float4 c) { return float4(c.a > 0.0001 ? c.rgb / max(c.a, 0.0001) : float3(0.0, 0.0, 0.0), c.a); }\n" \
	"float4 done(float3 c, float a) { a = saturate(a); return float4(saturate(c) * a, a); }\n"
// p[0..2]: matriz de color. p[3]: gamma y opacidad.
// `ONE`: por cuánto cuentan el brillo y el color que se suma. En «Corrección de color», menos en lo transparente.
#define MATRIX(ONE) "	c.rgb = pow(abs(c.rgb), float3(p[3].x, p[3].x, p[3].x));\n	float4 m = float4(c.rgb, " ONE ");\n	c.rgb = float3(dot(p[0], m), dot(p[1], m), dot(p[2], m));\n	return done(c.rgb, c.a * p[3].y);\n}"
#define ADJUST MATRIX("1.0")
static Shader color_fix{"color", TOOLS "float4 paint(float2 uv) {\n	float4 c = see(TEX(0, uv));\n" MATRIX("c.a"), {}};
// p[4]: color clave. p[5]: similitud, suavidad y derrame. p[6].xy: un punto.
static Shader color_key{"clave", TOOLS "float4 paint(float2 uv) {\n	float4 c = see(TEX(0, uv));\n	c.a *= saturate(max(distance(enc(c.rgb), p[4].rgb) - p[5].x, 0.0) / p[5].y);\n" ADJUST, {}};
static Shader chroma_key{"croma", TOOLS R"(
float2 tint(float3 c) { return float2(dot(c, float3(-0.100644, -0.338572, 0.439216)), dot(c, float3(0.439216, -0.398942, -0.040274))); }
float away(float2 uv) { return distance(p[4].xy, tint(enc(TEX(0, uv).rgb))); }
float4 paint(float2 uv) {
	float4 c = see(TEX(0, uv));
	// Cuatro puntos en cruz girada promedian los nueve de alrededor.
	float2 a = float2(p[6].x, p[6].y * 0.5), b = float2(p[6].x * 0.5, -p[6].y);
	float d = ((away(uv - a) + away(uv + a) + away(uv - b) + away(uv + b)) * 2.0 + distance(p[4].xy, tint(enc(c.rgb)))) / 9.0 - p[5].x;
	c.a *= pow(saturate(d / p[5].y), 1.5);
	float gray = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));
	c.rgb = lerp(float3(gray, gray, gray), c.rgb, pow(saturate(d / p[5].z), 1.5));
)" ADJUST, {}};
static Shader luma_key{"luz", TOOLS R"(
float4 paint(float2 uv) {
	float4 c = see(TEX(0, uv));
	float l = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));
	float low = saturate((l - p[0].x) / p[0].y), high = saturate((p[0].z - l) / p[0].w);
	return done(c.rgb, c.a * low * low * (3.0 - 2.0 * low) * high * high * (3.0 - 2.0 * high));
})", {}};
// Solo toca los puntos que cambian hacia los dos lados: lo liso queda igual y no se ve grano.
static Shader sharpen{"nitidez", TOOLS R"(
float4 paint(float2 uv) {
	float2 s = p[0].xy;
	float4 c = TEX(0, uv), l = TEX(0, uv - float2(s.x, 0.0)), r = TEX(0, uv + float2(s.x, 0.0)), u = TEX(0, uv - float2(0.0, s.y)), d = TEX(0, uv + float2(0.0, s.y));
	if ((distance(c, l) == 0.0 || distance(c, r) == 0.0) && (distance(c, u) == 0.0 || distance(c, d) == 0.0)) return c;
	float4 near = l + r + u + d + TEX(0, uv - s) + TEX(0, uv + s) + TEX(0, uv + float2(s.x, -s.y)) + TEX(0, uv + float2(-s.x, s.y));
	return saturate(c + (c * 8.0 - near) * p[0].z);
})", {}};
// p[0].x: 0 color, 1 opacidad, 2 multiplicar, 3 sumar, 4 restar. p[1]: color y opacidad. p[2]: dónde cae la imagen.
static Shader mask_paint{"mascara", TOOLS R"(
float4 paint(float2 uv) {
	float4 c = see(TEX(0, uv));
	float2 at = uv * p[2].xy + p[2].zw;
	float4 m = TEX(1, at);
	c.rgb *= p[1].rgb; c.a *= p[1].a;
	if (p[0].x < 1.5) return done(c.rgb, c.a * (p[0].x < 0.5 ? dot(m.rgb, float3(0.333333, 0.333333, 0.333333)) : m.a));
	return done(p[0].x < 2.5 ? c.rgb * m.rgb : p[0].x < 3.5 ? c.rgb + m.rgb : c.rgb - m.rgb, c.a);
})", {}};
// La tabla de colores va en una tira: tantos cuadrados como niveles de azul. p[0].x: niveles; p[0].y: cantidad.
static Shader lut_paint{"tabla", TOOLS R"(
float3 table(float3 c, float blue) { return TEX(1, float2((blue + (c.r * (p[0].x - 1.0) + 0.5) / p[0].x) / p[0].x, (c.g * (p[0].x - 1.0) + 0.5) / p[0].x)).rgb; }
float4 paint(float2 uv) {
	float4 c = see(TEX(0, uv));
	float3 at = enc(saturate(c.rgb));
	float b = at.b * (p[0].x - 1.0), low = floor(b);
	float3 t = lerp(dec(table(at, low)), dec(table(at, min(low + 1.0, p[0].x - 1.0))), b - low);
	return done(lerp(c.rgb, t, p[0].y), c.a);
})", {}};
static Shader mix_paint{"mezcla", "float4 paint(float2 uv) { return lerp(TEX(0, uv), TEX(1, uv), p[0].x); }", {}};
// p[0]: cuánto se corrió cada imagen. p[1].x: 1 si la primera va encima.
static Shader slide_paint{"deslizar", R"(
float4 paint(float2 uv) {
	float2 a = uv + p[0].xy, b = uv + p[0].zw;
	bool in_a = a.x >= 0.0 && a.y >= 0.0 && a.x <= 1.0 && a.y <= 1.0, in_b = b.x >= 0.0 && b.y >= 0.0 && b.x <= 1.0 && b.y <= 1.0;
	if (p[1].x > 0.5) return in_a ? TEX(0, a) : TEX(1, b);
	return in_b ? TEX(1, b) : TEX(0, a);
})", {}};
static Shader wipe_paint{"barrido", R"(
float4 paint(float2 uv) {
	float l = TEX(2, uv).r, t = p[0].x * (1.0 + p[0].y);
	if (p[0].z > 0.5) l = 1.0 - l;
	return lerp(TEX(0, uv), TEX(1, uv), saturate((t - l) / p[0].y));
})", {}};
// Video con máscara al lado o abajo. p[0]: dónde está la máscara; p[1].x: invertir; p[1].y: solo máscara.
static Shader matte_paint{"mate", R"(
float4 paint(float2 uv) {
	float2 at = uv * p[0].xy;
	float m = dot(TEX(2, at + p[0].zw).rgb, float3(0.2126, 0.7152, 0.0722));
	if (p[1].x > 0.5) m = 1.0 - m;
	float4 under = lerp(TEX(0, uv), TEX(1, uv), m);
	if (p[1].y > 0.5) return under;
	float4 s = TEX(2, at);
	return s + under * (1.0 - s.a);
})", {}};

// ---- Filtros
struct Filter {
	Str id, kind, key;
	json settings;
	bool on = true, dirty = true;
	Tex out, flat, extra;
	std::shared_ptr<SoundFilter> sound;
	std::deque<std::pair<uint64_t, Tex>> past;
	std::vector<Tex> spare;
	uint64_t since = 0;
	Texture *sized(int w, int h)
	{
		if (!out || out->w != w || out->h != h)
			out = gpu().create(w, h, Format::bgra, true);
		if (out)
			gpu().target(*out);
		return out.get();
	}
	Shot run(const Shot &s, uint64_t now);
};
struct Effects {
	std::vector<std::shared_ptr<Filter>> all;
};
std::shared_ptr<SoundFilter> sound_filter(const Str &kind, const json &settings);

static Color linear_of(uint32_t c)
{
	Color x = color_of(c);
	return {to_linear(x.r), to_linear(x.g), to_linear(x.b), x.a};
}
/// Matriz de contraste, brillo, saturación, tono y color, por filas y en ese orden.
static void adjust(Params &p, const json &s)
{
	float m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
	auto then = [&](const float n[3][4]) {
		float r[3][4];
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 4; j++)
				r[i][j] = n[i][0] * m[0][j] + n[i][1] * m[1][j] + n[i][2] * m[2][j] + (j == 3 ? n[i][3] : 0);
		memcpy(m, r, sizeof m);
	};
	const float L[] = {0.299f, 0.587f, 0.114f};
	float con = float(num(s, "contrast")), bri = float(num(s, "brightness")), sat = float(num(s, "saturation")) + 1, hue = float(num(s, "hue_shift") * M_PI / 180), n[3][4] = {};
	con = con < 0 ? 1 / (1 - con) : con + 1;
	for (int i = 0; i < 3; i++)
		n[i][i] = con, n[i][3] = bri;
	then(n);
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++)
			n[i][j] = L[j] * (1 - sat) + (i == j ? sat : 0);
		n[i][3] = 0;
	}
	then(n);
	// Giro alrededor del gris.
	float c = std::cos(hue), k = (1 - c) / 3, q = std::sin(hue) / std::sqrt(3.f);
	const float turn[3][4] = {{c + k, k + q, k - q, 0}, {k - q, c + k, k + q, 0}, {k + q, k - q, c + k, 0}};
	then(turn);
	Color mul = linear_of(uint32_t(num(s, "color_multiply", 0xFFFFFF))), add = linear_of(uint32_t(num(s, "color_add", 0)));
	const float mr[] = {mul.r, mul.g, mul.b}, ar[] = {add.r, add.g, add.b};
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 4; j++)
			n[i][j] = i == j ? mr[i] : j == 3 ? ar[i] : 0;
	then(n);
	memcpy(p.data(), m, sizeof m);
	float g = float(num(s, "gamma"));
	p[12] = g < 0 ? 1 - g : 1 / (g + 1), p[13] = float(num(s, "opacity", 1));
}
static Color key_of(const json &s)
{
	static const std::map<Str, uint32_t> named = {{"green", 0x00FF00}, {"blue", 0xFF9900}, {"red", 0x0000FF}, {"magenta", 0xFF00FF}};
	auto i = named.find(text(s, "key_color_type", "green"));
	return color_of(i == named.end() ? uint32_t(num(s, "key_color", 0x00FF00)) : i->second);
}
static bool size_of(const Str &v, double &a, double &b, bool &ratio)
{
	size_t at = v.find_first_of("x:");
	if (at == Str::npos)
		return false;
	a = std::atof(v.c_str()), b = std::atof(v.c_str() + at + 1), ratio = v[at] == ':';
	return a > 0 && b > 0;
}
/// Tabla .cube de una o tres dimensiones, o PNG de 512 × 512, en una tira de cuadrados.
static Tex load_lut(const Str &path, int &levels)
{
	std::vector<uint8_t> strip;
	auto put = [&](int r, int g, int b, float x, float y, float z) {
		uint8_t *p = &strip[size_t(g * levels * levels + b * levels + r) * 4];
		p[0] = uint8_t(std::lrint(std::clamp(z, 0.f, 1.f) * 255)), p[1] = uint8_t(std::lrint(std::clamp(y, 0.f, 1.f) * 255)), p[2] = uint8_t(std::lrint(std::clamp(x, 0.f, 1.f) * 255)), p[3] = 255;
	};
	if (path.size() > 5 && (path.ends_with(".cube") || path.ends_with(".CUBE"))) {
		std::ifstream f(std::filesystem::path(std::u8string(path.begin(), path.end())));
		Str line;
		std::vector<std::array<float, 3>> rows;
		int one = 0;
		levels = 0;
		float low[3] = {0, 0, 0}, high[3] = {1, 1, 1};
		while (std::getline(f, line)) {
			std::array<float, 3> v;
			if (sscanf(line.c_str(), "LUT_3D_SIZE %d", &levels) == 1 || sscanf(line.c_str(), "LUT_1D_SIZE %d", &one) == 1 || sscanf(line.c_str(), "DOMAIN_MIN %f %f %f", low, low + 1, low + 2) == 3 || sscanf(line.c_str(), "DOMAIN_MAX %f %f %f", high, high + 1, high + 2) == 3)
				continue;
			if (sscanf(line.c_str(), "%f %f %f", &v[0], &v[1], &v[2]) == 3)
				rows.push_back(v);
		}
		if (levels > 1 && levels <= 90 && rows.size() >= size_t(levels) * size_t(levels) * size_t(levels)) {
			strip.resize(size_t(levels) * size_t(levels) * size_t(levels) * 4);
			for (int b = 0, i = 0; b < levels; b++)
				for (int g = 0; g < levels; g++)
					for (int r = 0; r < levels; r++, i++)
						put(r, g, b, rows[size_t(i)][0], rows[size_t(i)][1], rows[size_t(i)][2]);
		} else if (one > 1 && rows.size() >= size_t(one)) {
			levels = 33;
			strip.resize(33 * 33 * 33 * 4);
			auto look = [&](int v, int c) {
				float x = float(v) / 32 * float(one - 1);
				int i = std::min(int(x), one - 2);
				return rows[size_t(i)][size_t(c)] + (rows[size_t(i) + 1][size_t(c)] - rows[size_t(i)][size_t(c)]) * (x - float(i));
			};
			for (int b = 0; b < 33; b++)
				for (int g = 0; g < 33; g++)
					for (int r = 0; r < 33; r++)
						put(r, g, b, look(r, 0), look(g, 1), look(b, 2));
		} else
			return nullptr;
	} else {
		Picture p;
		Str why;
		if (!load_picture(path, p, why, 1, Alpha::apart) || p.w != 512 || p.h != 512)
			return nullptr;
		levels = 64;
		strip.resize(64 * 64 * 64 * 4);
		for (int b = 0; b < 64; b++)
			for (int g = 0; g < 64; g++)
				memcpy(&strip[size_t(g * 64 * 64 + b * 64) * 4], &p.frames[0][size_t((b / 8 * 64 + g) * 512 + b % 8 * 64) * 4], 256);
	}
	// Son colores de pantalla: `read` los devolvería en luz lineal, así que se guardan ya convertidos para que vuelvan iguales.
	Tex t = gpu().create(levels * levels, levels, Format::rgba, false);
	if (!t)
		return nullptr;
	for (size_t i = 0; i < strip.size(); i += 4) {
		std::swap(strip[i], strip[i + 2]);
		for (int c = 0; c < 3; c++)
			strip[i + size_t(c)] = uint8_t(std::lrint(from_linear(float(strip[i + size_t(c)]) / 255) * 255));
	}
	gpu().update(*t, strip.data(), levels * levels * 4);
	return t;
}

Shot Filter::run(const Shot &s, uint64_t now)
{
	int w = s.tex->w, h = s.tex->h;
	const json &a = settings;
	auto full = [&] { return Quad::rect(0, 0, float(out->w), float(out->h)); };
	// `s` puede venir sin opacidad: el cuarto canal no vale y hay que copiarla antes.
	auto draw = [&](Shader &sh, const Params &p, const Texture *second = nullptr) -> Shot {
		Tex from = s.tex;
		if (s.solid) {
			if (!sized(w, h))
				return s;
			paint(*s.tex, full(), Blend::none, Scaling::point, 1, true);
			std::swap(out, flat);
			from = flat;
		}
		if (!sized(w, h))
			return s;
		Draw d{sh, {from.get(), second}, full()};
		d.p = p, d.blend = Blend::none;
		gpu().draw(d);
		return {out, false};
	};
	Params p = {};
	if (kind.starts_with("color_filter")) {
		adjust(p, a);
		return draw(color_fix, p);
	}
	if (kind.starts_with("color_key")) {
		adjust(p, a);
		Color k = key_of(a);
		p[16] = k.r, p[17] = k.g, p[18] = k.b;
		p[20] = float(num(a, "similarity", 80) / 1000), p[21] = std::max(0.0001f, float(num(a, "smoothness", 50) / 1000));
		return draw(color_key, p);
	}
	if (kind.starts_with("chroma_key")) {
		adjust(p, a);
		Color k = key_of(a);
		p[16] = k.r * -0.100644f + k.g * -0.338572f + k.b * 0.439216f, p[17] = k.r * 0.439216f + k.g * -0.398942f + k.b * -0.040274f;
		p[20] = float(num(a, "similarity", 400) / 1000), p[21] = std::max(0.0001f, float(num(a, "smoothness", 80) / 1000)), p[22] = std::max(0.0001f, float(num(a, "spill", 100) / 1000));
		p[24] = 1.f / float(w), p[25] = 1.f / float(h);
		return draw(chroma_key, p);
	}
	if (kind.starts_with("luma_key")) {
		float lo = float(num(a, "luma_min")), hi = float(num(a, "luma_max", 1));
		p[0] = lo - 0.0001f, p[1] = std::max(0.0001f, float(num(a, "luma_min_smooth"))), p[2] = hi + 0.0001f, p[3] = std::max(0.0001f, float(num(a, "luma_max_smooth")));
		return draw(luma_key, p);
	}
	if (kind.starts_with("sharpness")) {
		p[0] = 1.f / float(w), p[1] = 1.f / float(h), p[2] = float(num(a, "sharpness", 0.08));
		return draw(sharpen, p);
	}
	if (kind == "crop_filter") {
		int l = whole(a, "left"), t = whole(a, "top");
		bool rel = flag(a, "relative", true);
		int W = rel ? w - l - whole(a, "right") : whole(a, "cx"), H = rel ? h - t - whole(a, "bottom") : whole(a, "cy");
		if (W < 1 || H < 1)
			return {};
		W = std::min(W, 16384), H = std::min(H, 16384);
		if (!sized(W, H))
			return s;
		if (l < 0 || t < 0 || l + W > w || t + H > h) {
			// Un recorte negativo agrega borde transparente.
			Color none = {0, 0, 0, 0};
			gpu().target(*out, &none);
		}
		paint(*s.tex, Quad::rect(float(-l), float(-t), float(w), float(h)), Blend::none, Scaling::point, 1, s.solid);
		return {out, s.solid && l >= 0 && t >= 0 && l + W <= w && t + H <= h};
	}
	if (kind == "scale_filter") {
		double x, y;
		bool ratio;
		static const std::map<Str, Scaling> how = {{"point", Scaling::point}, {"bilinear", Scaling::linear}, {"bicubic", Scaling::bicubic}, {"lanczos", Scaling::lanczos}, {"area", Scaling::area}};
		if (!size_of(text(a, "resolution"), x, y, ratio))
			return s;
		int W = int(x), H = int(y);
		if (ratio)
			W = double(w) / h > x / y ? w : int(std::lround(h * x / y)), H = double(w) / h > x / y ? int(std::lround(w * y / x)) : h;
		W = std::clamp(W, 1, 8192), H = std::clamp(H, 1, 8192);
		if ((W == w && H == h) || !sized(W, H))
			return s;
		auto i = how.find(text(a, "sampling", "bicubic"));
		Scaling k = i == how.end() ? Scaling::bicubic : i->second;
		if (!flag(a, "undistort")) {
			paint(*s.tex, full(), Blend::none, k, 1, s.solid);
		} else {
			// El centro queda como está y los costados se estiran cada vez más.
			const int N = 64;
			double r = double(W) / H / (double(w) / h);
			auto f = [&](double v) { return v / r + (1 - 1 / r) * v * v * v; };
			for (int n = 0; n < N; n++) {
				double x0 = double(n) / N * 2 - 1, x1 = double(n + 1) / N * 2 - 1;
				paint(*s.tex, Quad::rect(float(W * n) / N, 0, float(W) / N, float(H), float(f(x0) / 2 + 0.5), 0, float(f(x1) / 2 + 0.5), 1), Blend::none, Scaling::linear, 1, s.solid);
			}
		}
		return {out, s.solid};
	}
	if (kind == "scroll_filter") {
		if (!since)
			since = now;
		double t = double(now - since) / 1e9;
		int W = flag(a, "limit_cx") ? std::clamp(whole(a, "cx", 100), 1, 8192) : w, H = flag(a, "limit_cy") ? std::clamp(whole(a, "cy", 100), 1, 8192) : h;
		double u = t * num(a, "speed_x") / w, v = t * num(a, "speed_y") / h;
		bool loop = flag(a, "loop", true);
		if (loop)
			u -= std::floor(u), v -= std::floor(v);
		Color none = {0, 0, 0, 0};
		if (!sized(W, H))
			return s;
		gpu().target(*out, &none);
		if (!loop) {
			paint(*s.tex, Quad::rect(float(-u * w), float(-v * h), float(w), float(h)), Blend::none, Scaling::linear, 1, s.solid);
			return {out, false};
		}
		Draw d{shaders::copy, {s.tex.get()}, Quad::rect(0, 0, float(W), float(H), float(u), float(v), float(u + double(W) / w), float(v + double(H) / h))};
		d.p = {1, s.solid ? 1.f : 0.f}, d.blend = Blend::none, d.wrap = true;
		gpu().draw(d);
		return {out, s.solid};
	}
	if (kind.starts_with("mask_filter")) {
		if (dirty) {
			Picture i;
			Str why;
			extra = load_picture(text(a, "image_path"), i, why, 1, Alpha::apart) ? gpu().create(i.w, i.h, Format::bgra, false, i.frames[0].data(), i.w * 4) : nullptr;
			dirty = false;
		}
		static const std::map<Str, float> types = {{"mask_color_filter.effect", 0}, {"mask_alpha_filter.effect", 1}, {"blend_mul_filter.effect", 2}, {"blend_add_filter.effect", 3}, {"blend_sub_filter.effect", 4}};
		if (!extra)
			return s;
		auto i = types.find(text(a, "type", "mask_color_filter.effect"));
		Color c = linear_of(uint32_t(num(a, "color", 0xFFFFFF)));
		p = {i == types.end() ? 0 : i->second, 0, 0, 0, c.r, c.g, c.b, float(num(a, "opacity", 1)), 1, 1, 0, 0};
		if (!flag(a, "stretch")) {
			// Conserva la forma de la imagen, centrada.
			double r = double(w) / h, m = double(extra->w) / extra->h;
			if (r > m)
				p[8] = float(r / m), p[10] = float((1 - r / m) / 2);
			else
				p[9] = float(m / r), p[11] = float((1 - m / r) / 2);
		}
		return draw(mask_paint, p, extra.get());
	}
	if (kind == "clut_filter") {
		if (dirty) {
			int n = 0;
			extra = load_lut(text(a, "image_path"), n);
			dirty = false;
		}
		if (!extra)
			return s;
		p = {float(extra->h), float(num(a, "clut_amount", 1))};
		return draw(lut_paint, p, extra.get());
	}
	if (kind == "gpu_delay" || kind == "async_delay_filter") {
		uint64_t wait = uint64_t(std::max(0.0, num(a, "delay_ms")) * 1e6);
		if (!wait) {
			past.clear(), spare.clear();
			return s;
		}
		// Hasta 1 GB de memoria de la tarjeta: con retrasos muy largos se guardan menos cuadros por segundo.
		uint64_t each = std::max<uint64_t>(SEC / 240, uint64_t(double(wait) * w * h * 4 / 1e9));
		if (past.empty() || now - past.back().first >= each) {
			Tex t;
			if (!spare.empty() && spare.back()->w == w && spare.back()->h == h)
				t = spare.back(), spare.pop_back();
			else
				spare.clear(), t = gpu().create(w, h, Format::bgra, true);
			if (t) {
				gpu().target(*t);
				paint(*s.tex, Quad::rect(0, 0, float(w), float(h)), Blend::none, Scaling::point, 1, s.solid);
				past.push_back({now, t});
			}
		}
		while (past.size() > 1 && past[1].first + wait <= now)
			spare.push_back(past.front().second), past.pop_front();
		return past.empty() || past.front().first + wait > now ? Shot{} : Shot{past.front().second, false};
	}
	return s; // los de HDR no cambian una imagen normal
}

void apply_filters(Used &u, const json &filters)
{
	if (!u.source)
		return;
	if (!u.effects)
		u.effects = std::make_shared<Effects>();
	std::vector<std::shared_ptr<Filter>> now;
	std::vector<std::shared_ptr<SoundFilter>> sounds;
	for (const json &d : filters) {
		Str id = text(d, "id"), kind = text(d, "tipo");
		const json &given = object(d, "ajustes");
		std::shared_ptr<Filter> f;
		for (auto &x : u.effects->all)
			if (x->id == id && x->kind == kind)
				f = x;
		Str key = given.dump();
		if (!f || f->key != key) {
			if (!f)
				f = std::make_shared<Filter>(), f->id = id, f->kind = kind;
			json fields, all;
			if (!effect_form(kind, given, fields, all)) {
				event("aviso", {{"fuente", u.source->id}, {"texto", "Este equipo no tiene el filtro «" + kind + "»."}});
				continue;
			}
			all.update(given);
			f->settings = all, f->key = key, f->dirty = true;
			if (u.source->line)
				f->sound = sound_filter(kind, all);
		}
		f->on = flag(d, "on", true);
		if (f->sound)
			f->sound->on = f->on, sounds.push_back(f->sound);
		now.push_back(f);
	}
	u.effects->all = std::move(now);
	if (u.source->line) {
		std::lock_guard<std::mutex> g(u.source->line->lock);
		u.source->line->filters = std::move(sounds);
	}
}
Shot apply_effects(Used &u, Shot s, uint64_t now)
{
	if (u.effects)
		for (auto &f : u.effects->all)
			if (f->on && s)
				s = f->run(s, now), s.mark = 0; // un filtro puede moverse solo o haber cambiado
	return s;
}
bool filter_of(Used &u, const Str &id, Str &kind, json &settings)
{
	if (u.effects)
		for (auto &f : u.effects->all)
			if (f->id == id)
				return kind = f->kind, settings = f->settings, true;
	return false;
}

// ---- Transiciones
/// Dibujos del barrido: cada punto dice en qué momento cambia, de 0 a 1.
static float wipe_at(const Str &n, float x, float y)
{
	auto tri = [](float v) { return std::abs(v - 2 * std::floor(v / 2 + 0.5f)); }; // sube y baja entre 0 y 1
	auto noise = [](float a, float b) {
		auto r = [](int i, int j) { uint32_t h = uint32_t(i) * 374761393u + uint32_t(j) * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return float((h ^ (h >> 16)) & 0xFFFF) / 65535; };
		float s = 0, k = 0.5f;
		for (int o = 0; o < 5; o++, a *= 2, b *= 2, k /= 2) {
			int i = int(std::floor(a)), j = int(std::floor(b));
			float u = a - float(i), v = b - float(j);
			u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
			s += k * ((r(i, j) * (1 - u) + r(i + 1, j) * u) * (1 - v) + (r(i, j + 1) * (1 - u) + r(i + 1, j + 1) * u) * v);
		}
		return s / 0.97f;
	};
	float cx = x - 0.5f, cy = y - 0.5f, wx = cx * 16 / 9, far = std::hypot(wx, cy) / 1.02f, turn = std::atan2(wx, -cy) / float(2 * M_PI);
	turn -= std::floor(turn);
	if (n == "linear-v") return y;
	if (n == "linear-topleft") return (x + y) / 2;
	if (n == "linear-topright") return (1 - x + y) / 2;
	if (n == "barndoor-h") return std::abs(cx) * 2;
	if (n == "barndoor-v") return std::abs(cy) * 2;
	if (n == "barndoor-topleft") return std::abs(x + y - 1);
	if (n == "barndoor-botleft") return std::abs(x - y);
	if (n == "blinds-h") return y * 8 - std::floor(y * 8);
	if (n == "box-topleft") return std::max(x, y);
	if (n == "box-topright") return std::max(1 - x, y);
	if (n == "box-botleft") return std::max(x, 1 - y);
	if (n == "box-botright") return std::max(1 - x, 1 - y);
	if (n == "burst") return std::clamp(far * 0.7f + tri(turn * 32) * 0.3f, 0.f, 1.f);
	if (n == "checkerboard-small") { int i = int(x * 16), j = int(y * 9); return ((i + j) & 1 ? 0.5f : 0) + (x * 16 - float(i)) / 2; }
	if (n == "circles") { float a = x * 16 - std::floor(x * 16) - 0.5f, b = y * 9 - std::floor(y * 9) - 0.5f; return std::min(1.f, std::hypot(a, b) / 0.71f); }
	if (n == "clock") return turn;
	if (n == "cloud") return noise(x * 6, y * 3.4f);
	if (n == "curtain") return std::clamp(y * 0.8f + tri(x * 12) * 0.2f, 0.f, 1.f);
	if (n == "fan") return std::abs(std::atan2(cx * 2, 1 - y)) / float(M_PI / 2);
	if (n == "fractal") return noise(x * 24, y * 13.5f);
	if (n == "iris") return far;
	if (n == "parallel-zigzag-h") { float v = x * 4 + tri(y * 12) * 0.5f; return v - std::floor(v); }
	if (n == "parallel-zigzag-v") { float v = y * 4 + tri(x * 20) * 0.5f; return v - std::floor(v); }
	if (n == "sinus9") return std::clamp(x * 0.8f + 0.1f + 0.1f * std::sin(y * float(M_PI) * 18), 0.f, 1.f);
	if (n == "spiral") { float v = far * 4 + turn; return std::clamp((std::floor(v) + (v - std::floor(v))) / 5, 0.f, 1.f); }
	if (n == "square") return std::max(std::abs(cx), std::abs(cy)) * 2;
	if (n == "squares") { float a = x * 16 - std::floor(x * 16) - 0.5f, b = y * 9 - std::floor(y * 9) - 0.5f; return std::max(std::abs(a), std::abs(b)) * 2; }
	if (n == "stripes") { float v = (x * 16 / 9 + y) * 6; return v - std::floor(v); }
	if (n == "strips-h") return int(y * 10) & 1 ? 1 - x : x;
	if (n == "strips-v") return int(x * 16) & 1 ? 1 - y : y;
	if (n == "watercolor") return std::clamp(noise(x * 5 + 9, y * 2.8f) * 0.7f + far * 0.3f, 0.f, 1.f);
	if (n == "zigzag-h") return std::clamp(x * 0.9f + tri(y * 12) * 0.1f, 0.f, 1.f);
	if (n == "zigzag-v") return std::clamp(y * 0.9f + tri(x * 20) * 0.1f, 0.f, 1.f);
	return x;
}
static const std::pair<const char *, const char *> WIPES[] = {{"linear-h", "Lineal horizontal"}, {"linear-v", "Lineal vertical"}, {"linear-topleft", "Lineal desde arriba a la izquierda"}, {"linear-topright", "Lineal desde arriba a la derecha"},
	{"barndoor-h", "Puertas horizontales"}, {"barndoor-v", "Puertas verticales"}, {"barndoor-topleft", "Puertas en diagonal"}, {"barndoor-botleft", "Puertas en la otra diagonal"}, {"blinds-h", "Persianas"}, {"box-topleft", "Caja desde arriba a la izquierda"},
	{"box-topright", "Caja desde arriba a la derecha"}, {"box-botleft", "Caja desde abajo a la izquierda"}, {"box-botright", "Caja desde abajo a la derecha"}, {"burst", "Estallido"}, {"checkerboard-small", "Tablero"}, {"circles", "Círculos"}, {"clock", "Reloj"},
	{"cloud", "Nube"}, {"curtain", "Cortina"}, {"fan", "Abanico"}, {"fractal", "Fractal"}, {"iris", "Iris"}, {"parallel-zigzag-h", "Zigzag paralelo horizontal"}, {"parallel-zigzag-v", "Zigzag paralelo vertical"}, {"sinus9", "Ondas"}, {"spiral", "Espiral"},
	{"square", "Cuadrado"}, {"squares", "Cuadrados"}, {"stripes", "Rayas"}, {"strips-h", "Tiras horizontales"}, {"strips-v", "Tiras verticales"}, {"watercolor", "Acuarela"}, {"zigzag-h", "Zigzag horizontal"}, {"zigzag-v", "Zigzag vertical"}};

/// El video de una transición, uno por lienzo.
struct Stinger {
	std::shared_ptr<Source> video;
	Str key;
	uint64_t since = 0;
	bool seen = false;
};
static std::map<Str, Stinger> stingers;
static const json &how() { return object(world.transition, "ajustes"); }

void transition_started(Canvas &c)
{
	if (text(world.transition, "tipo") != "obs_stinger_transition")
		return;
	Kind *k = kind_of("ffmpeg_source");
	if (!k)
		return;
	const json &s = how();
	Stinger &x = stingers[c.id];
	Str key = s.dump();
	if (!x.video || x.key != key) {
		x.video = k->make();
		x.video->line = std::make_shared<Line>();
		x.video->id = "transicion-" + c.id, x.video->kind = k->id, x.video->name = "Transición";
		x.video->settings = k->defaults;
		x.video->settings.update({{"is_local_file", true}, {"local_file", text(s, "path")}, {"looping", false}, {"clear_on_media_end", true}, {"restart_on_activate", true}, {"close_when_inactive", true}, {"hw_decode", flag(s, "hw_decode", true)}});
		x.key = key;
		x.video->update();
		if (x.video->line)
			apply_audio(x.video->id, *x.video, {{"volumen", 1}, {"pistas", 63}, {"escuchar", flag(s, "enable_monitoring") ? 2 : 0}}, c.id == world.main);
	}
	x.video->shown(true);
	x.since = now_ns(), x.seen = false;
}
static uint64_t cut_at(const json &s)
{
	double v = num(s, "transition_point");
	return uint64_t(whole(s, "tp_type") == 1 ? v / world.rate() * 1e9 : v * 1e6);
}
float transition_sound(Canvas &c, uint64_t now, float &leaving)
{
	double past = double(now - std::min(now, c.since)), t = c.ms > 0 ? past / 1e6 / c.ms : 1;
	bool video = text(world.transition, "tipo") == "obs_stinger_transition";
	if (video)
		t = past / std::max(1.0, 2.0 * double(cut_at(how())));
	t = std::clamp(t, 0.0, 1.0);
	if (!video || whole(how(), "audio_fade_style") == 1) {
		leaving = float(1 - t);
		return float(t);
	}
	// Una baja hasta el corte y la otra sube desde ahí.
	leaving = float(std::max(0.0, 1 - t * 2));
	return float(std::max(0.0, t * 2 - 1));
}
bool transition_ended(Canvas &c, double t)
{
	if (text(world.transition, "tipo") != "obs_stinger_transition")
		return t >= 1;
	auto i = stingers.find(c.id);
	uint64_t now = now_ns(), past = i == stingers.end() ? 0 : now - std::min(now, i->second.since);
	// Termina con el video. Si nunca dio imagen, no se queda esperando.
	if (i != stingers.end() && past < SEC * 120 && (past <= cut_at(how()) + SEC / 5 || (i->second.seen && i->second.video->shoot(now))) && (i->second.seen || past < std::max<uint64_t>(SEC * 2, cut_at(how()))))
		return false;
	if (i != stingers.end())
		i->second.video->shown(false);
	return true;
}
void draw_transition(Canvas &c, Texture &out, const Texture &from, const Texture &to, float t, uint64_t now)
{
	const json &s = how();
	Str kind = text(world.transition, "tipo", "fade_transition");
	Quad q = Quad::rect(0, 0, float(out.w), float(out.h));
	float ease = t < 0.5f ? 4 * t * t * t : 1 - std::pow(2 - 2 * t, 3.f) / 2;
	auto all = [&](const Texture &x) { paint(x, q, Blend::none, Scaling::point, 1, true); };
	auto draw = [&](Shader &sh, const Params &p, const Texture *third = nullptr) {
		Draw d{sh, {&from, &to, third}, q};
		d.p = p, d.blend = Blend::none;
		gpu().draw(d);
	};
	Str dir = text(s, "direction", "left");
	float dx = dir == "left" ? 1.f : dir == "right" ? -1.f : 0, dy = dir == "up" ? 1.f : dir == "down" ? -1.f : 0;
	Tex shot;
	if (kind == "obs_stinger_transition") {
		// El video se prepara antes de apuntar al lienzo.
		auto i = stingers.find(c.id);
		if (i != stingers.end())
			if (Shot v = i->second.video->shoot(now); v)
				shot = v.tex, i->second.seen = true;
	}
	static std::map<Str, Tex> maps;
	Str wipe;
	if (kind == "wipe_transition") {
		wipe = text(s, "luma_image", "linear-h.png");
		wipe = wipe.substr(0, wipe.find('.'));
		if (!maps[wipe]) {
			const int W = 960, H = 540;
			std::vector<uint8_t> p(size_t(W * H));
			for (int y = 0; y < H; y++)
				for (int x = 0; x < W; x++)
					p[size_t(y * W + x)] = uint8_t(std::lrint(std::clamp(wipe_at(wipe, (float(x) + 0.5f) / float(W), (float(y) + 0.5f) / float(H)), 0.f, 1.f) * 255));
			maps[wipe] = gpu().create(W, H, Format::r8, false, p.data(), W);
		}
	}
	gpu().target(out);
	if (kind == "swipe_transition") {
		// La que sale se corre y descubre a la nueva, o la nueva entra por encima.
		bool in = flag(s, "swipe_in");
		float k = in ? -(1 - ease) : ease;
		draw(slide_paint, in ? Params{0, 0, dx * k, dy * k, 0} : Params{dx * k, dy * k, 0, 0, 1});
	} else if (kind == "slide_transition") {
		draw(slide_paint, {dx * ease, dy * ease, -dx * (1 - ease), -dy * (1 - ease), 0});
	} else if (kind == "fade_to_color_transition") {
		Color k = color_of(uint32_t(num(s, "color", 0xFF000000)));
		float mid = std::clamp(float(num(s, "switch_point", 50) / 100), 0.001f, 0.999f), a = t < mid ? t / mid : (1 - t) / (1 - mid);
		all(t < mid ? from : to);
		k.a = a;
		paint_color(q, k);
	} else if (kind == "wipe_transition") {
		draw(wipe_paint, {t, std::max(0.001f, float(num(s, "luma_softness", 0.03))), flag(s, "luma_invert") ? 1.f : 0.f}, maps[wipe].get());
	} else if (kind == "obs_stinger_transition") {
		const Texture &under = now >= c.since + cut_at(s) ? to : from;
		int layout = whole(s, "track_matte_layout");
		if (shot && flag(s, "track_matte_enabled")) {
			Params p = {layout == 0 ? 0.5f : 1, layout == 1 ? 0.5f : 1, layout == 0 ? 0.5f : 0, layout == 1 ? 0.5f : 0, flag(s, "invert_matte") ? 1.f : 0.f, layout == 3 ? 1.f : 0.f};
			draw(matte_paint, p, shot.get());
		} else {
			all(under);
			if (shot)
				paint(*shot, q);
		}
	} else if (kind == "cut_transition")
		all(to);
	else
		draw(mix_paint, {t});
}

// ---- Formularios
namespace {
struct Form {
	Str id, name;
	int what; // 0 imagen, 1 sonido, 2 transición
	json defaults;
	std::function<json(const json &)> fields;
};
json words_of(const json &pairs)
{
	json o = json::array();
	for (const json &p : pairs)
		o.push_back(form::option(p[1].get<Str>(), p[0]));
	return o;
}
json sources_with_sound()
{
	json o = json::array({form::option("Ninguno", "none")});
	for (auto &[id, u] : world.sources)
		if (u.source && u.source->line)
			o.push_back(form::option(u.source->name, u.source->name));
	return o;
}
void then(json &f, const json &more)
{
	for (const json &x : more)
		f.push_back(x);
}
json colors(const json &) { return json::array({form::real("contrast", "Contraste", -4, 4, 0.01, "", true), form::real("brightness", "Luminosidad", -1, 1, 0.0001, "", true), form::real("gamma", "Gamma", -1, 1, 0.01, "", true)}); }
json key_fields(const json &s, bool chroma)
{
	json f = json::array({form::choice("key_color_type", "Tipo de clave de Color", words_of(chroma ? json::parse(R"j([["green","Verde"],["blue","Azul"],["magenta","Magenta"],["custom","Color personalizado"]])j") : json::parse(R"j([["green","Verde"],["blue","Azul"],["red","Rojo"],["magenta","Magenta"],["custom","Color personalizado"]])j")))});
	if (text(s, "key_color_type") == "custom")
		f.push_back(form::color("key_color", "Color clave"));
	then(f, {form::whole("similarity", "Similitud (1-1000)", 1, 1000, 1, "", true), form::whole("smoothness", "Suavidad (1-1000)", 1, 1000, 1, "", true)});
	if (chroma)
		f.push_back(form::whole("spill", "Reducción del vertido de color clave (1-1000)", 1, 1000, 1, "", true));
	f.push_back(form::real("opacity", "Opacidad", 0, 1, 0.0001, "", true));
	then(f, colors(s));
	return f;
}
const json DIRECTIONS = json::parse(R"j([["left","Izquierda"],["right","Derecha"],["up","Arriba"],["down","Abajo"]])j");
const char *PICTURES = "Imágenes (*.bmp *.jpg *.jpeg *.tga *.gif *.png *.webp);;Todos los archivos (*.*)";
json expander(const json &s, bool upward)
{
	json f = json::array();
	if (!upward)
		f.push_back(form::choice("presets", "Preajustes", words_of(json::parse(R"j([["expander","Expansor"],["gate","Puerta"]])j"))));
	then(f, {upward ? form::real("ratio", "Relación", 0, 1, 0.1, ":1", true) : form::real("ratio", "Relación", 1, text(s, "presets") == "gate" ? 40 : 20, 0.1, ":1", true), form::real("threshold", "Umbral", -60, 0, 0.1, " dB", true), form::whole("attack_time", "Ataque", 1, 100, 1, " ms", true),
				form::whole("release_time", "Liberar", 1, 1000, 1, " ms", true), form::real("output_gain", "Ganancia de salida", -32, 32, 0.1, " dB", true),
				form::choice("detector", "Detección", words_of(json::parse(R"j([["RMS","RMS"],["peak","Pico"]])j")))});
	if (upward)
		f.push_back(form::whole("knee_width", "Amplitud de curva", 0, 20, 1, " dB", true));
	return f;
}
const std::vector<Form> &forms()
{
	auto none = [](const json &) { return json::array(); };
	static const std::vector<Form> all = {
		{"mask_filter_v2", "Imagen máscara/mezcla", 0, {{"type", "mask_color_filter.effect"}, {"color", 0xFFFFFF}, {"opacity", 1.0}},
			[](const json &) {
				return json::array({form::choice("type", "Tipo", words_of(json::parse(R"j([["mask_color_filter.effect","Máscara alfa (canal de color)"],["mask_alpha_filter.effect","Máscara alfa (canal alfa)"],["blend_mul_filter.effect","Mezcla (multiplicar)"],["blend_add_filter.effect","Mezcla (sumar)"],["blend_sub_filter.effect","Mezcla (restar)"]])j"))),
					form::path("image_path", "Ruta", PICTURES), form::color("color", "Color"), form::real("opacity", "Opacidad", 0, 1, 0.0001, "", true), form::toggle("stretch", "Expandir imagen (sin conservar su forma)")});
			}},
		{"crop_filter", "Recortar/Acolchar", 0, {{"relative", true}},
			[](const json &s) {
				bool r = flag(s, "relative", true);
				json f = json::array({form::toggle("relative", "Relativo"), form::whole("left", r ? "Izquierda" : "X", -8192, 8192), form::whole("top", r ? "Arriba" : "Y", -8192, 8192)});
				then(f, r ? json::array({form::whole("right", "Derecha", -8192, 8192), form::whole("bottom", "Abajo", -8192, 8192)}) : json::array({form::whole("cx", "Ancho", 0, 8192), form::whole("cy", "Alto", 0, 8192)}));
				return f;
			}},
		{"gain_filter", "Ganancia", 1, {{"db", 0.0}}, [](const json &) { return json::array({form::real("db", "Ganancia", -30, 30, 0.1, " dB", true)}); }},
		{"basic_eq_filter", "Ecualizador de 3 bandas", 1, {{"low", 0.0}, {"mid", 0.0}, {"high", 0.0}},
			[](const json &) { return json::array({form::real("high", "Alto", -20, 20, 0.1, " dB", true), form::real("mid", "Medio", -20, 20, 0.1, " dB", true), form::real("low", "Bajos", -20, 20, 0.1, " dB", true)}); }},
		{"hdr_tonemap_filter", "Mapeo de tonos HDR (anulación)", 0, {{"transform", 0}, {"sdr_white_level_nits", 300}},
			[](const json &) { return json::array({form::note("override_info", "El video HDR ya se adapta solo. Este filtro no cambia las fuentes SDR."), form::choice("transform", "Transformación de tono", words_of(json::parse(R"j([[0,"SDR: Reinhard"],[1,"HDR: maxRGB"],[2,"SDR: maxRGB"]])j")), "entero"), form::whole("sdr_white_level_nits", "Nivel de blanco SDR", 80, 480, 1, " nits")}); }},
		{"sdr_on_hdr_filter", "Componer SDR en HDR (anular)", 0, {{"gamma", 1}, {"sdr_white_level_nits", 300}},
			[](const json &) { return json::array({form::note("override_info", "La mezcla de SDR y HDR ya se hace sola. Este filtro no cambia las fuentes HDR."), form::choice("gamma", "Gamma", words_of(json::parse(R"j([[1,"sRGB"],[2,"Fuerza"]])j")), "entero"), form::whole("sdr_white_level_nits", "Nivel de blanco SDR", 80, 480, 1, " nits")}); }},
		{"color_filter_v2", "Corrección de color", 0, {{"gamma", 0.0}, {"contrast", 0.0}, {"brightness", 0.0}, {"saturation", 0.0}, {"hue_shift", 0.0}, {"opacity", 1.0}, {"color_multiply", 0xFFFFFF}, {"color_add", 0}},
			[](const json &) {
				return json::array({form::real("gamma", "Gamma", -3, 3, 0.01, "", true), form::real("contrast", "Contraste", -4, 4, 0.01, "", true), form::real("brightness", "Luminosidad", -1, 1, 0.0001, "", true), form::real("saturation", "Saturación", -1, 5, 0.01, "", true),
					form::real("hue_shift", "Cambio de tonalidad", -180, 180, 0.01, "", true), form::real("opacity", "Opacidad", 0, 1, 0.0001, "", true), form::color("color_multiply", "Multiplicar color"), form::color("color_add", "Añadir color")});
			}},
		{"scale_filter", "Escala/Relación de Aspecto", 0, {{"sampling", "bicubic"}, {"resolution", "Ninguno"}, {"undistort", false}},
			[](const json &) {
				json sizes = json::array();
				for (const char *n : {"Ninguno", "16:9", "16:10", "4:3", "1:1", "9:16"})
					sizes.push_back(form::option(n, n));
				for (auto &[_, c] : world.canvases)
					sizes.push_back(form::option(std::to_string(c.w) + "x" + std::to_string(c.h), std::to_string(c.w) + "x" + std::to_string(c.h)));
				return json::array({form::choice("sampling", "Filtrado de escala", words_of(json::parse(R"j([["point","Punto"],["bilinear","Bilineal"],["bicubic","Bicúbico"],["lanczos","Lanczos"],["area","Área"]])j"))), form::choice("resolution", "Resolución", sizes, "texto", true),
					form::toggle("undistort", "No distorsionar el centro de la imagen al escalar desde una ultrapanorámica")});
			}},
		{"scroll_filter", "Desplazamiento", 0, {{"limit_size", false}, {"cx", 100}, {"cy", 100}, {"loop", true}},
			[](const json &s) {
				json f = json::array({form::real("speed_x", "Velocidad Horizontal", -500, 500, 1, "", true), form::real("speed_y", "Velocidad Vertical", -500, 500, 1, "", true), form::toggle("limit_cx", "Limitar el ancho")});
				if (flag(s, "limit_cx"))
					f.push_back(form::whole("cx", "Ancho", 1, 8192));
				f.push_back(form::toggle("limit_cy", "Limitar la altura"));
				if (flag(s, "limit_cy"))
					f.push_back(form::whole("cy", "Alto", 1, 8192));
				f.push_back(form::toggle("loop", "Bucle"));
				return f;
			}},
		{"gpu_delay", "Retardo de procesamiento", 0, json::object(), [](const json &) { return json::array({form::whole("delay_ms", "Retardo", 0, 500, 1, " ms")}); }},
		{"color_key_filter_v2", "Filtro de color", 0, {{"opacity", 1.0}, {"contrast", 0.0}, {"brightness", 0.0}, {"gamma", 0.0}, {"key_color", 0xFF00}, {"key_color_type", "green"}, {"similarity", 80}, {"smoothness", 50}}, [](const json &s) { return key_fields(s, false); }},
		{"clut_filter", "Aplicar LUT", 0, {{"clut_amount", 1.0}, {"passthrough_alpha", false}}, [](const json &) { return json::array({form::path("image_path", "Ruta", "PNG/Cube (*.cube *.png)"), form::real("clut_amount", "Cantidad", 0, 1, 0.0001, "", true), form::toggle("passthrough_alpha", "Traspasar alfa")}); }},
		{"sharpness_filter_v2", "Filtro de enfoque", 0, {{"sharpness", 0.08}}, [](const json &) { return json::array({form::real("sharpness", "Nitidez", 0, 1, 0.01, "", true)}); }},
		{"chroma_key_filter_v2", "Fondo croma", 0, {{"opacity", 1.0}, {"contrast", 0.0}, {"brightness", 0.0}, {"gamma", 0.0}, {"key_color", 0xFF00}, {"key_color_type", "green"}, {"similarity", 400}, {"smoothness", 80}, {"spill", 100}}, [](const json &s) { return key_fields(s, true); }},
		{"async_delay_filter", "Retardo de Vídeo (asíncrono)", 0, json::object(), [](const json &) { return json::array({form::whole("delay_ms", "Retardo", 0, 20000, 1, " ms")}); }},
		{"noise_suppress_filter_v2", "Eliminación de ruido", 1, {{"suppress_level", -30}, {"method", "rnnoise"}},
			[](const json &s) {
				json f = json::array({form::choice("method", "Método", words_of(json::parse(R"j([["speex","Speex (bajo uso de CPU, baja calidad)"],["rnnoise","RNNoise (buena calidad, más uso de CPU)"]])j")))});
				if (text(s, "method") == "speex")
					f.push_back(form::whole("suppress_level", "Nivel de eliminación", -60, 0, 1, " dB", true));
				return f;
			}},
		{"invert_polarity_filter", "Invertir polaridad", 1, json::object(), none},
		{"noise_gate_filter", "Puerta anti-ruidos", 1, {{"open_threshold", -26.0}, {"close_threshold", -32.0}, {"attack_time", 25}, {"hold_time", 200}, {"release_time", 150}},
			[](const json &) {
				return json::array({form::real("close_threshold", "Umbral de clausura", -96, 0, 1, " dB", true), form::real("open_threshold", "Umbral de apertura", -96, 0, 1, " dB", true), form::whole("attack_time", "Tiempo de Ataque", 0, 10000, 1, " ms"), form::whole("hold_time", "Tiempo de espera", 0, 10000, 1, " ms"),
					form::whole("release_time", "Tiempo de liberación", 0, 10000, 1, " ms")});
			}},
		{"compressor_filter", "Compresor", 1, {{"ratio", 10.0}, {"threshold", -18.0}, {"attack_time", 6}, {"release_time", 60}, {"output_gain", 0.0}, {"sidechain_source", "none"}},
			[](const json &) {
				return json::array({form::real("ratio", "Relación", 1, 32, 0.5, ":1", true), form::real("threshold", "Umbral", -60, 0, 0.1, " dB", true), form::whole("attack_time", "Ataque", 1, 500, 1, " ms", true), form::whole("release_time", "Liberar", 1, 1000, 1, " ms", true),
					form::real("output_gain", "Ganancia de salida", -32, 32, 0.1, " dB", true), form::choice("sidechain_source", "Fuente de atenuación/reducción", sources_with_sound())});
			}},
		{"limiter_filter", "Limitador", 1, {{"threshold", -6.0}, {"release_time", 60}}, [](const json &) { return json::array({form::real("threshold", "Umbral", -60, 0, 0.1, " dB", true), form::whole("release_time", "Liberar", 1, 1000, 1, " ms", true)}); }},
		{"expander_filter", "Expansor", 1, {{"presets", "expander"}, {"ratio", 2.0}, {"threshold", -40.0}, {"attack_time", 10}, {"release_time", 50}, {"output_gain", 0.0}, {"detector", "RMS"}}, [](const json &s) { return expander(s, false); }},
		{"upward_compressor_filter", "Compresor ascendente", 1, {{"ratio", 0.5}, {"threshold", -20.0}, {"attack_time", 10}, {"release_time", 50}, {"output_gain", 0.0}, {"detector", "RMS"}, {"knee_width", 10}}, [](const json &s) { return expander(s, true); }},
		{"luma_key_filter_v2", "Clave Luma", 0, {{"luma_max", 1.0}, {"luma_min", 0.0}, {"luma_max_smooth", 0.0}, {"luma_min_smooth", 0.0}},
			[](const json &) { return json::array({form::real("luma_max", "Máx. Luma", 0, 1, 0.0001, "", true), form::real("luma_max_smooth", "Suavizado Máximo Luma", 0, 1, 0.0001, "", true), form::real("luma_min", "Min. Luma", 0, 1, 0.0001, "", true), form::real("luma_min_smooth", "Suavizado Mínimo Luma", 0, 1, 0.0001, "", true)}); }},
		{"cut_transition", "Corte", 2, json::object(), none},
		{"fade_transition", "Desvanecimiento", 2, json::object(), none},
		{"swipe_transition", "Deslizar", 2, {{"direction", "left"}}, [](const json &) { return json::array({form::choice("direction", "Dirección", words_of(DIRECTIONS)), form::toggle("swipe_in", "Deslizar hacia adentro")}); }},
		{"slide_transition", "Diapositiva", 2, {{"direction", "left"}}, [](const json &) { return json::array({form::choice("direction", "Dirección", words_of(DIRECTIONS))}); }},
		{"obs_stinger_transition", "Stinger", 2, {{"hw_decode", true}},
			[](const json &s) {
				return json::array({form::path("path", "Archivo de vídeo", "Archivos de vídeo (*.mp4 *.ts *.mov *.wmv *.flv *.mkv *.avi *.gif *.webm);;Todos los archivos (*.*)"), form::choice("tp_type", "Tipo de punto de transición", words_of(json::parse(R"j([[0,"Tiempo"],[1,"Fotograma"]])j")), "entero"),
					form::toggle("hw_decode", "Usar decodificación por hardware cuando esté disponible"), form::whole("transition_point", "Punto de transición", 0, 120000, 1, whole(s, "tp_type") == 1 ? "" : " ms"),
					form::group("track_matte_enabled", "Usar una pista mate", json::array({form::choice("track_matte_layout", "Disposición de la pista mate", words_of(json::parse(R"j([[0,"Mismo archivo, uno al lado del otro (stinger a la izquierda, pista mate a la derecha)"],[1,"Mismo archivo, apilado (stinger encima, pista mate debajo)"],[3,"Solo máscara"]])j")), "entero"), form::toggle("invert_matte", "Invertir los colores mate")}), true),
					form::choice("audio_fade_style", "Estilo de fundido de audio", words_of(json::parse(R"j([[0,"Desvanecer hasta el punto de transición y luego aparecer gradualmente"],[1,"Transición suave"]])j")), "entero"), form::toggle("enable_monitoring", "Escuchar el sonido")});
			}},
		{"fade_to_color_transition", "Desvanecer a Color", 2, {{"color", 0xFF000000}, {"switch_point", 50}}, [](const json &) { return json::array({form::color("color", "Color"), form::whole("switch_point", "Pico de color", 0, 100, 1, "%", true)}); }},
		{"wipe_transition", "Luma Wipe", 2, {{"luma_image", "linear-h.png"}, {"luma_softness", 0.03}, {"luma_invert", false}},
			[](const json &) {
				json o = json::array();
				for (auto &[file, name] : WIPES)
					o.push_back(form::option(name, Str(file) + ".png"));
				return json::array({form::choice("luma_image", "Imagen", o), form::real("luma_softness", "Suavizado", 0, 1, 0.05), form::toggle("luma_invert", "Invertir")});
			}},
	};
	return all;
}
json list_of(bool transitions)
{
	json o = json::array();
	for (const Form &f : forms())
		if ((f.what == 2) == transitions)
			o.push_back(transitions ? json{{"tipo", f.id}, {"base", f.id}, {"nombre", f.name}} : json{{"tipo", f.id}, {"base", f.id}, {"nombre", f.name}, {"imagen", f.what == 0}, {"sonido", f.what == 1}, {"camara", f.what == 1 || f.id == "async_delay_filter"}});
	return o;
}
}
json filter_kinds() { return list_of(false); }
json transition_kinds() { return list_of(true); }
bool effect_form(const Str &kind, const json &settings, json &fields, json &defaults)
{
	for (const Form &f : forms())
		// Los documentos viejos pueden traer la versión anterior de un filtro, sin el «_v2».
		if (f.id == kind || f.id == kind + "_v2") {
			defaults = f.defaults;
			json all = defaults;
			all.update(settings);
			fields = f.fields(all);
			return true;
		}
	return false;
}
