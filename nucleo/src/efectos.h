// Filtros y transiciones.
#pragma once
#include "nucleo.h"
void apply_filters(Used &u, const json &filters);
Shot apply_effects(Used &u, Shot s, uint64_t now);
void transition_started(Canvas &c);
bool transition_ended(Canvas &c, double t);
/// Cuánto suena la escena que entra, y en `leaving` la que sale.
float transition_sound(Canvas &c, uint64_t now, float &leaving);
void draw_transition(Canvas &c, Texture &out, const Texture &from, const Texture &to, float t, uint64_t now);
/// Tipo y ajustes de un filtro puesto en una fuente.
bool filter_of(Used &u, const Str &id, Str &kind, json &settings);
json filter_kinds();
json transition_kinds();
/// Formulario de un filtro o de una transición. Vacío si no existe.
bool effect_form(const Str &kind, const json &settings, json &fields, json &defaults);
