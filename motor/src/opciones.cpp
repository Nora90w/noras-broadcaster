// Pasa a JSON lo que libobs declara: tipos disponibles y sus formularios.
#include "motor.h"

static void push(obs_data_array_t *a, const std::function<void(obs_data_t *)> &fill)
{
	OBSDataAutoRelease d = obs_data_create();
	fill(d);
	obs_data_array_push_back(a, d);
}
static void set(obs_data_t *d, const char *k, const char *v)
{
	if (v && *v)
		obs_data_set_string(d, k, v);
}

void describe_kinds(obs_data_t *out)
{
	OBSDataArrayAutoRelease sources = obs_data_array_create(), filters = obs_data_array_create(), transitions = obs_data_array_create(), encoders = obs_data_array_create();
	const char *id, *plain;
	for (size_t i = 0; obs_enum_input_types2(i, &id, &plain); i++) {
		uint32_t f = obs_get_source_output_flags(id);
		if (f & (OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_DEPRECATED))
			continue;
		push(sources, [&](obs_data_t *d) {
			set(d, "tipo", id);
			set(d, "base", plain);
			set(d, "nombre", obs_source_get_display_name(id));
			obs_data_set_bool(d, "imagen", f & OBS_SOURCE_VIDEO);
			obs_data_set_bool(d, "sonido", f & OBS_SOURCE_AUDIO);
		});
	}
	for (size_t i = 0; obs_enum_filter_types(i, &id); i++) {
		uint32_t f = obs_get_source_output_flags(id);
		if (f & (OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_DEPRECATED))
			continue;
		push(filters, [&](obs_data_t *d) {
			set(d, "tipo", id);
			set(d, "nombre", obs_source_get_display_name(id));
			obs_data_set_bool(d, "imagen", f & OBS_SOURCE_VIDEO);
			obs_data_set_bool(d, "sonido", f & OBS_SOURCE_AUDIO);
			obs_data_set_bool(d, "camara", f & OBS_SOURCE_ASYNC); // solo para cámaras y videos
		});
	}
	for (size_t i = 0; obs_enum_transition_types(i, &id); i++)
		push(transitions, [&](obs_data_t *d) {
			set(d, "tipo", id);
			set(d, "nombre", obs_source_get_display_name(id));
		});
	for (size_t i = 0; obs_enum_encoder_types(i, &id); i++) {
		uint32_t caps = obs_get_encoder_caps(id);
		if (caps & (OBS_ENCODER_CAP_DEPRECATED | OBS_ENCODER_CAP_INTERNAL))
			continue;
		push(encoders, [&](obs_data_t *d) {
			set(d, "tipo", id);
			set(d, "nombre", obs_encoder_get_display_name(id));
			set(d, "codec", obs_get_encoder_codec(id));
			obs_data_set_bool(d, "imagen", obs_get_encoder_type(id) == OBS_ENCODER_VIDEO);
			obs_data_set_bool(d, "grafica", caps & OBS_ENCODER_CAP_PASS_TEXTURE);
		});
	}
	obs_data_set_array(out, "fuentes", sources);
	obs_data_set_array(out, "filtros", filters);
	obs_data_set_array(out, "transiciones", transitions);
	obs_data_set_array(out, "codificadores", encoders);
	OBSDataArrayAutoRelease monitors = obs_data_array_create();
	obs_enum_audio_monitoring_devices(
		[](void *a, const char *name, const char *id) {
			push(static_cast<obs_data_array_t *>(a), [&](obs_data_t *d) {
				set(d, "nombre", name);
				set(d, "dispositivo", id);
			});
			return true;
		},
		monitors.Get());
	obs_data_set_array(out, "altavoces", monitors);
}

static void fields(obs_properties_t *props, obs_data_t *settings, obs_data_array_t *out)
{
	static const char *TYPE[] = {"", "si", "entero", "decimal", "texto", "archivo", "lista", "color", "boton", "letra", "varios", "fps", "grupo", "color_alfa"};
	for (obs_property_t *p = obs_properties_first(props); p; obs_property_next(&p)) {
		if (!obs_property_visible(p))
			continue;
		auto type = obs_property_get_type(p);
		if (type <= OBS_PROPERTY_INVALID || type > OBS_PROPERTY_COLOR_ALPHA)
			continue;
		push(out, [&](obs_data_t *d) {
			set(d, "clave", obs_property_name(p));
			set(d, "nombre", obs_property_description(p));
			set(d, "ayuda", obs_property_long_description(p));
			set(d, "clase", TYPE[type]);
			if (!obs_property_enabled(p))
				obs_data_set_bool(d, "fijo", true);
			switch (type) {
			case OBS_PROPERTY_INT:
				obs_data_set_int(d, "min", obs_property_int_min(p));
				obs_data_set_int(d, "max", obs_property_int_max(p));
				obs_data_set_int(d, "paso", obs_property_int_step(p));
				obs_data_set_bool(d, "barra", obs_property_int_type(p) == OBS_NUMBER_SLIDER);
				set(d, "unidad", obs_property_int_suffix(p));
				break;
			case OBS_PROPERTY_FLOAT:
				obs_data_set_double(d, "min", obs_property_float_min(p));
				obs_data_set_double(d, "max", obs_property_float_max(p));
				obs_data_set_double(d, "paso", obs_property_float_step(p));
				obs_data_set_bool(d, "barra", obs_property_float_type(p) == OBS_NUMBER_SLIDER);
				set(d, "unidad", obs_property_float_suffix(p));
				break;
			case OBS_PROPERTY_TEXT: {
				auto t = obs_property_text_type(p);
				set(d, "modo", t == OBS_TEXT_PASSWORD ? "secreto" : t == OBS_TEXT_MULTILINE ? "largo" : t == OBS_TEXT_INFO ? "nota" : "corto");
				break;
			}
			case OBS_PROPERTY_PATH: {
				auto t = obs_property_path_type(p);
				set(d, "modo", t == OBS_PATH_DIRECTORY ? "carpeta" : t == OBS_PATH_FILE_SAVE ? "guardar" : "abrir");
				set(d, "filtro", obs_property_path_filter(p));
				break;
			}
			case OBS_PROPERTY_LIST: {
				auto f = obs_property_list_format(p);
				set(d, "valor", f == OBS_COMBO_FORMAT_INT ? "entero" : f == OBS_COMBO_FORMAT_FLOAT ? "decimal" : f == OBS_COMBO_FORMAT_BOOL ? "si" : "texto");
				obs_data_set_bool(d, "libre", obs_property_list_type(p) == OBS_COMBO_TYPE_EDITABLE);
				OBSDataArrayAutoRelease a = obs_data_array_create();
				for (size_t i = 0, n = obs_property_list_item_count(p); i < n; i++)
					push(a, [&](obs_data_t *o) {
						set(o, "nombre", obs_property_list_item_name(p, i));
						if (f == OBS_COMBO_FORMAT_INT)
							obs_data_set_int(o, "v", obs_property_list_item_int(p, i));
						else if (f == OBS_COMBO_FORMAT_FLOAT)
							obs_data_set_double(o, "v", obs_property_list_item_float(p, i));
						else if (f == OBS_COMBO_FORMAT_BOOL)
							obs_data_set_bool(o, "v", obs_property_list_item_bool(p, i));
						else {
							const char *v = obs_property_list_item_string(p, i);
							obs_data_set_string(o, "v", v ? v : "");
						}
						if (obs_property_list_item_disabled(p, i))
							obs_data_set_bool(o, "fijo", true);
					});
				obs_data_set_array(d, "de", a);
				break;
			}
			case OBS_PROPERTY_EDITABLE_LIST:
				set(d, "filtro", obs_property_editable_list_filter(p));
				obs_data_set_bool(d, "archivos", obs_property_editable_list_type(p) != OBS_EDITABLE_LIST_TYPE_STRINGS);
				break;
			case OBS_PROPERTY_GROUP: {
				obs_data_set_bool(d, "marca", obs_property_group_type(p) == OBS_GROUP_CHECKABLE);
				OBSDataArrayAutoRelease a = obs_data_array_create();
				fields(obs_property_group_content(p), settings, a);
				obs_data_set_array(d, "de", a);
				break;
			}
			default:
				break;
			}
		});
	}
}

/// Busca una fuente o, si se indica, uno de sus filtros.
static obs_source_t *target(obs_data_t *in)
{
	Str source = text(in, "fuente"), filter = text(in, "filtro");
	auto s = world.sources.find(source);
	if (s == world.sources.end())
		return nullptr;
	if (filter.empty())
		return s->second.source;
	auto f = s->second.filters.find(filter);
	return f == s->second.filters.end() ? nullptr : f->second.source.Get();
}

static void answer(obs_properties_t *props, obs_data_t *settings, obs_data_t *out)
{
	OBSDataArrayAutoRelease a = obs_data_array_create();
	if (props) {
		obs_properties_apply_settings(props, settings);
		fields(props, settings, a);
		obs_properties_destroy(props);
	}
	obs_data_set_array(out, "campos", a);
	// Los valores, incluidos los que vienen de fábrica.
	OBSDataAutoRelease all = obs_data_get_defaults(settings);
	obs_data_apply(all, settings);
	obs_data_set_obj(out, "valores", all);
}

void describe_properties(obs_data_t *in, obs_data_t *out)
{
	if (obs_source_t *s = target(in)) {
		OBSDataAutoRelease settings = obs_source_get_settings(s);
		return answer(obs_source_properties(s), settings, out);
	}
	Str kind = text(in, "tipo");
	OBSDataAutoRelease given = object(in, "ajustes");
	bool encoder = flag(in, "codificador");
	OBSDataAutoRelease settings = encoder ? obs_encoder_defaults(kind.c_str()) : obs_get_source_defaults(kind.c_str());
	if (!settings)
		throw Problem{"Ese tipo no está disponible en este equipo."};
	obs_data_apply(settings, given);
	// El expansor de OBS, y en Linux sus cámaras, se cierran de golpe si se les pide el formulario sin una fuente de verdad.
	bool real = false;
#ifdef _WIN32
	const char *id = nullptr;
	for (size_t i = 0; !encoder && !real && obs_enum_filter_types(i, &id); i++)
		real = kind == id;
#else
	real = !encoder;
#endif
	if (real) {
		// Con sus propios ajustes: compartir los de aquí libera dos veces los valores de fábrica.
		OBSDataAutoRelease own = obs_data_create();
		obs_data_apply(own, given);
		OBSSourceAutoRelease made = obs_source_create_private(kind.c_str(), kind.c_str(), own);
		answer(made ? obs_source_properties(made) : nullptr, settings, out);
		return;
	}
	answer(encoder ? obs_get_encoder_properties(kind.c_str()) : obs_get_source_properties(kind.c_str()), settings, out);
}

void press_button(obs_data_t *in, obs_data_t *out)
{
	obs_source_t *s = target(in);
	if (!s)
		throw Problem{"Esa fuente no existe."};
	obs_properties_t *props = obs_source_properties(s);
	if (obs_property_t *p = obs_properties_get(props, text(in, "clave").c_str()))
		obs_property_button_clicked(p, s);
	OBSDataAutoRelease settings = obs_source_get_settings(s);
	answer(props, settings, out);
}
