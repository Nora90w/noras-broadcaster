// Color del monitor: cuentas que no dependen de la marca de la tarjeta.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

/// Lo que la persona le cambió a su pantalla.
struct Look {
	static constexpr int POINTS = 16;
	float vivid = 1; // 0 es gris, 1 sin cambios y 2 el doble
	bool curved = false;
	std::array<float, POINTS> curve{}; // salida para la entrada (i / 15)²: hay más puntos en lo oscuro
	bool plain() const { return std::abs(vivid - 1) <= 0.005f && !curved; }
};
/// Cuánto se aleja de lo normal un ajuste con su mínimo, su valor de fábrica y su máximo.
inline float level_of(int now, int low, int usual, int high)
{
	if (high <= usual || usual <= low)
		return 1;
	int d = std::clamp(now, low, high) - usual;
	return 1 + float(d) / float(d < 0 ? usual - low : high - usual);
}
/// La saturación que hay dentro de una matriz de color: cada canal se aleja o se acerca al gris en la misma medida.
/// Si la matriz hace otra cosa (girar el tono, corregir el panel), no se toca nada.
inline float saturation_of(const double (&m)[3][3])
{
	double low = 1e9, high = -1e9, sum = 0;
	for (int in = 0; in < 3; in++)
		for (int out = 0; out < 3; out++)
			if (in != out) {
				double s = m[in][in] - m[out][in];
				low = std::min(low, s), high = std::max(high, s), sum += s / 6;
			}
	for (auto &row : m)
		if (std::abs(row[0] + row[1] + row[2] - 1) > 0.08)
			return 1;
	return high - low > 0.12 || sum < 0 || sum > 3 ? 1 : float(sum);
}
/// La tabla de brillo, contraste y gamma que Windows le da a la pantalla: 256 pasos de rojo, verde y azul.
/// Se toma el canal más alto de cada paso, así un filtro de luz nocturna no tiñe el video. Una calibración leve tampoco cuenta:
/// corrige defectos de ese monitor y en otro se vería mal.
inline void curve_of(const uint16_t (&ramp)[3][256], Look &look)
{
	std::array<float, 256> v;
	float off = 0, last = 0;
	for (int i = 0; i < 256; i++) {
		v[i] = float(std::max({ramp[0][i], ramp[1][i], ramp[2][i]})) / 65535;
		if (v[i] + 0.002f < last)
			return; // no es un ajuste de brillo
		last = v[i];
		// Algunos controladores dejan la tabla en pasos de 256: el blanco queda en 65280.
		off = std::max(off, std::abs(v[i] - float(i) / 255));
	}
	if (off < 0.03f || v[255] < 0.4f)
		return;
	look.curved = true;
	for (int i = 0; i < Look::POINTS; i++) {
		float x = float(i) / float(Look::POINTS - 1), at = x * x * 255;
		int a = std::min(int(at), 254);
		look.curve[i] = v[a] + (v[a + 1] - v[a]) * (at - float(a));
	}
}
