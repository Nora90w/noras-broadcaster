// Los tipos disponibles y sus formularios, con las mismas claves que ya usa el documento.
#include "efectos.h"

namespace form {
static json field(const char *key, const char *name, const char *kind, json more = json::object())
{
	more["clave"] = key, more["nombre"] = name, more["clase"] = kind;
	return more;
}
static json range(json f, const char *unit, bool slider)
{
	f["barra"] = slider;
	if (*unit)
		f["unidad"] = unit;
	return f;
}
json toggle(const char *key, const char *name) { return field(key, name, "si"); }
json whole(const char *key, const char *name, int min, int max, int step, const char *unit, bool slider) { return range(field(key, name, "entero", {{"min", min}, {"max", max}, {"paso", step}}), unit, slider); }
json real(const char *key, const char *name, double min, double max, double step, const char *unit, bool slider) { return range(field(key, name, "decimal", {{"min", min}, {"max", max}, {"paso", step}}), unit, slider); }
json words(const char *key, const char *name, const char *mode) { return field(key, name, "texto", {{"modo", mode}}); }
json note(const char *key, const char *name) { return field(key, name, "texto", {{"modo", "nota"}}); }
json path(const char *key, const char *name, const char *filter, const char *mode) { return field(key, name, "archivo", {{"modo", mode}, {"filtro", filter}}); }
json choice(const char *key, const char *name, json options, const char *value, bool free) { return field(key, name, "lista", {{"valor", value}, {"libre", free}, {"de", std::move(options)}}); }
json option(const Str &name, json value) { return {{"nombre", name}, {"v", std::move(value)}}; }
json color(const char *key, const char *name, bool alpha) { return field(key, name, alpha ? "color_alfa" : "color"); }
json button(const char *key, const char *name) { return field(key, name, "boton"); }
json font(const char *key, const char *name) { return field(key, name, "letra"); }
json files(const char *key, const char *name, const char *filter) { return field(key, name, "varios", {{"filtro", filter}, {"archivos", true}}); }
json group(const char *key, const char *name, json fields, bool checkable) { return field(key, name, "grupo", {{"marca", checkable}, {"de", std::move(fields)}}); }
}

void describe_kinds(json &out)
{
	json sources = json::array();
	for (const Kind &k : kinds())
		if (!k.hidden)
			sources.push_back({{"tipo", k.id}, {"base", k.base}, {"nombre", k.name}, {"imagen", k.video}, {"sonido", k.audio}});
	out["fuentes"] = sources;
	out["filtros"] = filter_kinds();
	out["transiciones"] = transition_kinds();
	out["codificadores"] = encoder_kinds();
	out["altavoces"] = monitor_devices();
	out["letras"] = fonts();
}
void describe_properties(const json &in, json &out)
{
	Str filter = text(in, "filtro"), kind = text(in, "tipo");
	json given = object(in, "ajustes"), fields = json::array(), defaults = json::object();
	Used *u = find_source(text(in, "fuente"));
	if (u && u->source) {
		if (filter.empty()) {
			kind = u->source->kind, given = u->source->settings;
		} else if (!filter_of(*u, filter, kind, given))
			throw Problem{"Ese filtro no existe."};
	}
	if (flag(in, "codificador")) {
		defaults = encoder_defaults(kind);
		defaults.update(given);
		fields = encoder_fields(kind, defaults);
	} else if (Kind *k = filter.empty() ? kind_of(kind) : nullptr) {
		defaults = k->defaults;
		defaults.update(given);
		if (k->fields)
			fields = k->fields(defaults, u ? u->source.get() : nullptr);
	} else {
		if (!effect_form(kind, given, fields, defaults))
			throw Problem{"Ese tipo no está disponible en este equipo."};
		defaults.update(given);
	}
	out["campos"] = fields, out["valores"] = defaults;
}
void press_button(const json &in, json &out)
{
	Used *u = find_source(text(in, "fuente"));
	if (!u || !u->source)
		throw Problem{"Esa fuente no existe."};
	if (text(in, "filtro").empty())
		u->source->press(text(in, "clave"));
	describe_properties(in, out);
}
