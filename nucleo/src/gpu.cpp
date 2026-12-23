#include "gpu.h"

static const char COPY[] = R"(
float4 paint(float2 uv) {
	float4 c = TEX(0, uv);
	if (p[0].y > 0.5) c.a = 1.0;
	return c * p[0].x;
})";
static const char SOLID[] = "float4 paint(float2 uv) { return p[0]; }";
// Rec. 709, rango limitado.
static const char LUMA[] = R"(
float4 paint(float2 uv) {
	float3 c = TEX(0, uv).rgb;
	return float4(dot(c, float3(0.182586, 0.614231, 0.062007)) + 0.062745, 0.0, 0.0, 1.0);
})";
// La muestra de color cae entre dos filas y sobre la primera de cada dos columnas, como espera H.264.
static const char CHROMA[] = R"(
float4 paint(float2 uv) {
	float3 c = TEX(0, uv + float2(-0.75, 0.0) * p[0].xy).rgb * 0.5 + TEX(0, uv + float2(0.25, 0.0) * p[0].xy).rgb * 0.5;
	return float4(dot(c, float3(-0.100644, -0.338572, 0.439216)) + 0.501961, dot(c, float3(0.439216, -0.398942, -0.040274)) + 0.501961, 0.0, 1.0);
})";
#define SAMPLE4(weights)                                                                                      \
	"\nfloat4 paint(float2 uv) {\n"                                                                           \
	"	float2 at = uv / p[1].xy - 0.5, base = floor(at), f = at - base;\n"                                   \
	"	float4 sum = float4(0.0, 0.0, 0.0, 0.0); float all = 0.0;\n"                                          \
	"	for (int y = -2; y <= 3; y++) for (int x = -2; x <= 3; x++) {\n"                                      \
	"		float w = weight(abs(float(x) - f.x)) * weight(abs(float(y) - f.y));\n"                           \
	"		if (w == 0.0) continue;\n"                                                                        \
	"		sum += TEX(0, clamp((base + float2(float(x), float(y)) + 0.5) * p[1].xy, p[2].xy, p[2].zw)) * w; all += w;\n" \
	"	}\n"                                                                                                  \
	"	float4 c = clamp(sum / all, 0.0, 1.0);\n	if (p[0].y > 0.5) c.a = 1.0;\n	return c * p[0].x;\n}"
static const char BICUBIC[] = R"(
float weight(float x) {
	if (x < 1.0) return (1.5 * x - 2.5) * x * x + 1.0;
	if (x < 2.0) return ((-0.5 * x + 2.5) * x - 4.0) * x + 2.0;
	return 0.0;
})" SAMPLE4();
static const char LANCZOS[] = R"(
float weight(float x) {
	if (x < 0.0001) return 1.0;
	if (x >= 3.0) return 0.0;
	float a = x * 3.14159265;
	return 3.0 * sin(a) * sin(a / 3.0) / (a * a);
})" SAMPLE4();
// Promedia todo lo que cae dentro de cada punto de destino. p[1].zw: puntos de origen por punto de destino.
static const char AREA[] = R"(
float4 paint(float2 uv) {
	float2 size = max(p[1].zw, float2(1.0, 1.0));
	float2 a = uv / p[1].xy - size * 0.5, b = a + size, first = floor(a);
	float4 sum = float4(0.0, 0.0, 0.0, 0.0); float all = 0.0;
	// De a dos puntos por lectura: la tarjeta los mezcla sola con el peso de cada uno, y se lee la cuarta parte.
	for (int y = 0; y < 12; y += 2) {
		float2 h = float2(max(min(b.y, first.y + float(y) + 1.0) - max(a.y, first.y + float(y)), 0.0), max(min(b.y, first.y + float(y) + 2.0) - first.y - float(y) - 1.0, 0.0));
		float hy = h.x + h.y;
		if (hy <= 0.0) break;
		for (int x = 0; x < 12; x += 2) {
			float2 w = float2(max(min(b.x, first.x + float(x) + 1.0) - max(a.x, first.x + float(x)), 0.0), max(min(b.x, first.x + float(x) + 2.0) - first.x - float(x) - 1.0, 0.0));
			float hx = w.x + w.y;
			if (hx <= 0.0) break;
			sum += TEX(0, clamp((first + float2(float(x) + w.y / hx, float(y) + h.y / hy) + 0.5) * p[1].xy, p[2].xy, p[2].zw)) * (hx * hy); all += hx * hy;
		}
	}
	float4 c = sum / max(all, 0.0001);
	if (p[0].y > 0.5) c.a = 1.0;
	return c * p[0].x;
})";
// Video de cámaras y archivos. p[0..2]: filas de la matriz de color. Queda en valores de pantalla.
#define YUV_END "	c = float3(dot(p[0], float4(c, 1.0)), dot(p[1], float4(c, 1.0)), dot(p[2], float4(c, 1.0)));\n	return float4(saturate(c), 1.0);\n}"
static const char NV12[] = "\nfloat4 paint(float2 uv) {\n	float3 c = float3(TEX(0, uv).r, TEX(1, uv).rg);\n" YUV_END;
static const char I420[] = "\nfloat4 paint(float2 uv) {\n	float3 c = float3(TEX(0, uv).r, TEX(1, uv).r, TEX(2, uv).r);\n" YUV_END;
// YUY2 (p[3].x = 0) y UYVY (1), dos puntos por cada cuatro bytes.
static const char PACKED[] = R"(
float4 paint(float2 uv) {
	float4 s = TEX(0, uv);
	float odd = step(0.5, frac(uv.x * p[3].y * 0.5));
	float3 c = p[3].x < 0.5 ? float3(lerp(s.r, s.b, odd), s.g, s.a) : float3(lerp(s.g, s.a, odd), s.r, s.b);
)" YUV_END;

namespace shaders {
Shader copy{"copy", COPY, {}}, solid{"solid", SOLID, {}}, luma{"luma", LUMA, {}}, chroma{"chroma", CHROMA, {}}, bicubic{"bicubic", BICUBIC, {}}, lanczos{"lanczos", LANCZOS, {}}, area{"area", AREA, {}},
	from_nv12{"nv12", NV12, {}}, from_i420{"i420", I420, {}}, from_packed{"packed", PACKED, {}};
}

void paint(const Texture &t, const Quad &q, Blend blend, Scaling s, float opacity, bool solid, bool linear)
{
	auto side = [&](int a, int b) { return std::hypot(q.xy[b][0] - q.xy[a][0], q.xy[b][1] - q.xy[a][1]); };
	float u = std::abs(q.uv[3][0] - q.uv[0][0]) * t.w, v = std::abs(q.uv[3][1] - q.uv[0][1]) * t.h;
	float rx = u / std::max(1.f, side(0, 1)), ry = v / std::max(1.f, side(0, 2));
	// Al achicar mucho, leer solo cuatro puntos deja bordes y letras cortadas.
	if (s == Scaling::automatic)
		s = std::max(rx, ry) > 1.6f ? Scaling::area : Scaling::linear;
	if (s == Scaling::area && std::max(rx, ry) <= 1)
		s = Scaling::linear;
	Shader &sh = s == Scaling::bicubic ? shaders::bicubic : s == Scaling::lanczos ? shaders::lanczos : s == Scaling::area ? shaders::area : shaders::copy;
	Draw d{sh, {&t}, q};
	// Lo opaco y derecho tapa lo de abajo: no hace falta leerlo para mezclar.
	bool straight = q.xy[0][1] == q.xy[1][1] && q.xy[0][0] == q.xy[2][0];
	d.blend = blend == Blend::normal && solid && opacity >= 1 && straight ? Blend::none : blend;
	d.smooth = s == Scaling::linear || s == Scaling::area;
	d.linear = linear;
	float hx = 0.5f / t.w, hy = 0.5f / t.h;
	d.p = {opacity, solid ? 1.f : 0.f, 0, 0, 1.f / t.w, 1.f / t.h, std::min(rx, 11.f), std::min(ry, 11.f),
		std::min(q.uv[0][0], q.uv[3][0]) + hx, std::min(q.uv[0][1], q.uv[3][1]) + hy, std::max(q.uv[0][0], q.uv[3][0]) - hx, std::max(q.uv[0][1], q.uv[3][1]) - hy};
	gpu().draw(d);
}
void paint_color(const Quad &q, Color c, Blend blend, bool linear)
{
	Draw d{shaders::solid, {}, q};
	d.blend = blend, d.linear = linear;
	auto f = [&](float v) { return (linear ? to_linear(v) : v) * c.a; };
	d.p = {f(c.r), f(c.g), f(c.b), c.a};
	gpu().draw(d);
}
