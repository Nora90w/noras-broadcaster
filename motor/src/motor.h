// nora-motor: motor de video de Nora's Broadcaster sobre libobs.
// Copyright (C) 2026 Nora's Broadcaster. GPL-3.0-or-later.
#pragma once
#include <atomic>
#include <obs.hpp>
#include <util/platform.h>
#include <functional>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

using Str = std::string;

// Lectura corta de los objetos JSON. Un dato que falta toma el valor indicado.
inline Str text(obs_data_t *d, const char *k, const char *def = "")
{
	const char *s = obs_data_has_user_value(d, k) ? obs_data_get_string(d, k) : def;
	return s ? s : "";
}
inline double num(obs_data_t *d, const char *k, double def = 0)
{
	return obs_data_has_user_value(d, k) ? obs_data_get_double(d, k) : def;
}
inline bool flag(obs_data_t *d, const char *k, bool def = false)
{
	return obs_data_has_user_value(d, k) ? obs_data_get_bool(d, k) : def;
}
inline OBSDataAutoRelease object(obs_data_t *d, const char *k)
{
	OBSDataAutoRelease o = obs_data_get_obj(d, k);
	return o ? std::move(o) : OBSDataAutoRelease(obs_data_create());
}
void each(obs_data_t *d, const char *list, const std::function<void(obs_data_t *)> &f);
Str json(obs_data_t *d);

/// Error que se muestra a la persona.
struct Problem {
	Str text;
};

/// Escribe una línea JSON hacia la app.
void emit(obs_data_t *d);
void event(const char *name, const std::function<void(obs_data_t *)> &fill = {});

// ---- Estado: lienzos, escenas y fuentes
struct Filter {
	OBSSourceAutoRelease source;
	Str kind, settings;
};
struct Meter {
	obs_volmeter_t *meter = nullptr;
	std::mutex lock;
	float peak = -INFINITY, magnitude = -INFINITY;
	~Meter();
};
struct Source {
	OBSSourceAutoRelease source;
	Str same; // otra fuente idéntica con la que comparte la captura
	Str kind, settings;
	std::map<Str, Filter> filters;
	std::unique_ptr<Meter> meter;
	bool global = false;
	uint32_t width = 0, height = 0;
};
struct Scene {
	OBSSceneAutoRelease scene;
	Str canvas;
	std::map<Str, OBSSceneItem> items;
	std::map<Str, Str> from; // fuente que usa cada elemento
};
struct Canvas {
	Str id;
	OBSCanvasAutoRelease canvas;
	uint32_t width = 0, height = 0;
	OBSSourceAutoRelease transition;
	Str transition_key, scene;
	bool main = false;
};
/// Todo lo que sigue se toca solo desde el hilo de órdenes; `lock` protege la lectura desde otros hilos.
struct World {
	std::recursive_mutex lock;
	std::map<Str, Source> sources;
	std::map<Str, Scene> scenes;
	std::map<Str, Canvas> canvases;
	int fps = 60, den = 1; // 60000/1001 son 59,94 cuadros por segundo
	bool idle = false;
};
extern World world;

/// Aplica solo lo que cambió del documento de estado.
void apply_state(obs_data_t *state);
void show_scene(const Str &canvas, const Str &scene, int ms);
void set_idle(bool idle);
void clear_world();
Canvas &canvas_of(const Str &id);
obs_source_t *find_source(const Str &id);

// ---- Formularios que declara libobs
void describe_kinds(obs_data_t *out);
void describe_properties(obs_data_t *in, obs_data_t *out);
void press_button(obs_data_t *in, obs_data_t *out);

// ---- Salidas
void start_output(obs_data_t *in);
void stop_output(const Str &id, bool now);
void stop_all();
bool any_output();
void output_stats(obs_data_t *out);
void save_replay();
void pause_output(const Str &id, bool on);
void split_output(const Str &id);

// ---- Vistas previas
/// Veces que se dibujó alguna vista previa.
extern std::atomic<uint64_t> previews_drawn;
extern std::atomic<bool> gaming;
bool watch_previews();
bool previews_seen();
void start_previews();
void set_view(obs_data_t *in);
void drop_views();
void run_windows();  // hilo que atiende las ventanas
void stop_windows();
void screenshot(obs_data_t *in);
void register_web();
/// Ventana de donde salen todos los elementos web.
void set_sheet(obs_data_t *in);
void drop_sheet();
/// Bytes de enlaces y widgets copiados desde que abrió el motor.
uint64_t sheet_copied();
void register_service();
