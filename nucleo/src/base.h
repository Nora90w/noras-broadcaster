// nora-nucleo: motor de video y sonido propio de Nora's Broadcaster.
// Copyright (C) 2026 Nora's Broadcaster. GPL-3.0-or-later.
#pragma once
#include "../terceros/json.hpp"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

using Str = std::string;
using json = nlohmann::json;
constexpr uint64_t SEC = 1000000000;

/// Error que se muestra a la persona.
struct Problem {
	Str text;
};

/// Escribe una línea JSON hacia la app.
void emit(const json &d);
void open_wire();
void event(const char *name, json d = json::object());
enum class Level { error = 100, warning = 200, info = 300 };
void note(Level level, const char *format, ...);

/// Reloj del sistema en nanosegundos. Todo el motor usa el mismo.
uint64_t now_ns();
void sleep_ms(uint32_t ms);
/// Espera precisa hasta ese momento.
void sleep_until(uint64_t ns);
/// Como `sleep_until`, sin gastar procesador en la última media milésima: puede despertar un poco después.
void nap_until(uint64_t ns);
void name_thread(const char *name);
/// CPU y RAM de este proceso.
double cpu_percent();
double ram_mb();

// Lectura corta: un dato que falta, o de otra clase, toma el valor indicado.
inline Str text(const json &d, const char *k, const char *def = "")
{
	auto i = d.find(k);
	return i != d.end() && i->is_string() ? i->get<Str>() : def;
}
inline double num(const json &d, const char *k, double def = 0)
{
	auto i = d.find(k);
	return i == d.end() ? def : i->is_number() ? i->get<double>() : i->is_boolean() ? double(i->get<bool>()) : def;
}
inline int whole(const json &d, const char *k, int def = 0) { return int(std::llround(num(d, k, def))); }
inline bool flag(const json &d, const char *k, bool def = false)
{
	auto i = d.find(k);
	return i == d.end() ? def : i->is_boolean() ? i->get<bool>() : i->is_number() ? i->get<double>() != 0 : def;
}
inline const json &object(const json &d, const char *k)
{
	static const json EMPTY = json::object();
	auto i = d.find(k);
	return i != d.end() && i->is_object() ? *i : EMPTY;
}
inline const json &list(const json &d, const char *k)
{
	static const json EMPTY = json::array();
	auto i = d.find(k);
	return i != d.end() && i->is_array() ? *i : EMPTY;
}
/// Los colores llegan como los guarda OBS: 0xAABBGGRR.
struct Color {
	float r, g, b, a;
};
inline Color color_of(uint32_t c) { return {float(c & 255) / 255, float(c >> 8 & 255) / 255, float(c >> 16 & 255) / 255, float(c >> 24) / 255}; }
inline float to_linear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }
inline float from_linear(float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; }
