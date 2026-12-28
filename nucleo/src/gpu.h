// La tarjeta gráfica, con lo justo para dibujar cuadros. OpenGL en Linux y Direct3D 11 en Windows.
// La fila 0 de una textura es siempre la de arriba. El color va multiplicado por la opacidad, en luz lineal.
#pragma once
#include "base.h"
#include <array>

enum class Format { bgra, rgba, r8, rg8, half };
struct Texture {
	int w = 0, h = 0;
	Format format = Format::bgra;
	virtual ~Texture() = default;
};
using Tex = std::shared_ptr<Texture>;
enum class Blend { none, normal, add, subtract, screen, multiply, lighten, darken };
/// Cuatro esquinas: arriba izquierda, arriba derecha, abajo izquierda, abajo derecha.
struct Quad {
	float xy[4][2], uv[4][2];
	static Quad rect(float x, float y, float w, float h, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1)
	{
		return {{{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}}, {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}}};
	}
};
using Params = std::array<float, 32>;
/// Un programa de la tarjeta. `body` define `float4 paint(float2 uv)` y lee t0 a t3 con TEX(n, uv) y p[0] a p[7].
struct Shader {
	const char *name, *body;
	std::shared_ptr<void> made;
};
struct Draw {
	Shader &shader;
	std::array<const Texture *, 4> tex = {};
	Quad quad;
	Params p = {};
	Blend blend = Blend::normal;
	bool smooth = true;
	/// Lee y escribe en luz lineal. En falso, los números pasan tal cual.
	bool linear = true;
	/// Repite la imagen en vez de estirar el borde.
	bool wrap = false;
};
/// Copia de una textura hacia la RAM, sin frenar a la tarjeta.
struct Readback {
	virtual ~Readback() = default;
	virtual void copy(const Texture &t) = 0;
	/// Espera la copia y da acceso a las filas. Hay que llamar a `unmap`.
	virtual const uint8_t *map(int &stride) = 0;
	/// Si la copia ya llegó y leerla no espera a la tarjeta.
	virtual bool ready() { return true; }
	virtual void unmap() = 0;
};
/// Superficie dentro de una ventana del sistema.
struct Surface {
	virtual ~Surface() = default;
	virtual void resize(int w, int h) = 0;
	/// Si hay lugar para otra imagen. Con la tarjeta ocupada por un juego, dibujar sin lugar detiene a todo el motor.
	virtual bool ready() { return true; }
	/// Falso si el monitor va atrasado y la imagen no se mostró.
	virtual bool show() = 0;
};
class Gpu {
public:
	virtual ~Gpu() = default;
	virtual Str name() = 0;
	virtual Tex create(int w, int h, Format f, bool target, const void *data = nullptr, int stride = 0) = 0;
	virtual void update(Texture &t, const void *data, int stride) = 0;
	/// Empieza a dibujar en `t`. Sin `clear`, conserva lo que había.
	virtual void target(Texture &t, const Color *clear = nullptr) = 0;
	virtual void target(Surface &s, int w, int h, const Color &clear) = 0;
	virtual void clip(int x, int y, int w, int h) = 0;
	virtual void draw(const Draw &d) = 0;
	virtual std::unique_ptr<Readback> readback(int w, int h, Format f) = 0;
	virtual std::unique_ptr<Surface> surface(uint64_t window, int w, int h) = 0;
	virtual void flush() = 0;
	/// Nadie dibujará por un rato: devuelve la memoria que guarda el controlador.
	virtual void rest() {}
	/// Si la tarjeta se reinició, por ejemplo al actualizar su controlador, o volvió después de faltar. Todo lo abierto en ella ya no sirve.
	virtual bool lost() { return false; }
	/// Una sola cosa a la vez usa la tarjeta. Se puede entrar varias veces desde el mismo hilo.
	virtual void enter() = 0;
	virtual void leave() = 0;
#ifdef _WIN32
	virtual void *device() = 0;
	/// Envuelve una textura de Direct3D. `format` como se lee.
	virtual Tex wrap(void *texture) = 0;
#endif
};
/// Deja el motivo en `why` si no se pudo.
bool open_gpu(Str &why);
void close_gpu();
Gpu &gpu();
struct Using {
	Using() { gpu().enter(); }
	~Using() { gpu().leave(); }
	Using(const Using &) = delete;
};

// ---- Dibujos comunes
namespace shaders {
extern Shader copy, solid, luma, chroma, bicubic, lanczos, area, from_nv12, from_i420, from_packed;
}
/// Cómo se agranda o achica.
enum class Scaling { automatic, point, linear, bicubic, lanczos, area };
/// Dibuja `t` con ese suavizado. `opacity` de 0 a 1. `solid`: la textura no trae opacidad.
void paint(const Texture &t, const Quad &q, Blend blend = Blend::normal, Scaling s = Scaling::linear, float opacity = 1, bool solid = false, bool linear = true);
void paint_color(const Quad &q, Color c, Blend blend = Blend::normal, bool linear = true);
