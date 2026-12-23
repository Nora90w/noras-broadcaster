// Cuadros de cámaras y archivos hacia la tarjeta.
#pragma once
#include <atomic>
#include "nucleo.h"
struct SwsContext;
/// Sube cuadros de FFmpeg y los deja listos para dibujar.
class Loader {
public:
	~Loader();
	/// `range` y `space` a la fuerza; vacíos, los que diga el cuadro.
	Shot load(const Frame &f, const Str &space = "", const Str &range = "");
	/// Traduce a lo que la tarjeta entiende. Se puede llamar desde el hilo que descomprime.
	Frame ready(const Frame &f);
	std::atomic<bool> linear_alpha{false}; // la opacidad se aplica en luz lineal

private:
	Tex plane[3], out;
	int kind = -1;
	SwsContext *sws = nullptr;
};
