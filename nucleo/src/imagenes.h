#pragma once
#include "nucleo.h"
/// Una imagen, o varias si es animada, lista para la tarjeta: BGRA.
/// Cómo viene la opacidad: multiplicada sobre los valores de pantalla (lo normal, y lo que hace OBS), en luz lineal o aparte.
enum class Alpha { screen, linear, apart };
struct Picture {
	int w = 0, h = 0;
	std::vector<std::vector<uint8_t>> frames;
	std::vector<uint64_t> until; // cuándo termina cada una, en ns
};
bool load_picture(const Str &path, Picture &out, Str &why, size_t most = 600, Alpha alpha = Alpha::screen);
/// Prepara puntos BGRA que traen la opacidad aparte.
void premultiply(uint8_t *bgra, size_t points, Alpha alpha = Alpha::screen);
