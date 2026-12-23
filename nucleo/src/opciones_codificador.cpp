// Opciones avanzadas de cada codificador, con las claves que ya guarda la app.
#include "nucleo.h"
namespace {
json pick(const char *key, const char *name, const char *pairs, const char *value = "texto")
{
	json o = json::array();
	for (const json &p : json::parse(pairs))
		o.push_back(p.is_array() ? form::option(p[1].get<Str>(), p[0]) : form::option(p.get<Str>(), p));
	return form::choice(key, name, o, value);
}
const char *AUTO_KEY = "Intervalo de fotogramas clave (0=auto)";
bool is(const Str &k, const char *part) { return k.find(part) != Str::npos; }
}
json encoder_fields(const Str &k, const json &s)
{
	json f = json::array();
	auto add = [&](json x) { f.push_back(std::move(x)); };
	Str rc = text(s, "rate_control", "CBR");
	bool audio = is(k, "aac") || is(k, "opus") || is(k, "pcm") || is(k, "alac") || is(k, "flac");
	bool rate = rc == "CBR" || rc == "VBR" || rc == "ABR" || rc == "cbr";
	if (audio) {
		if (is(k, "aac") || is(k, "opus"))
			add(form::whole("bitrate", "Tasa de bits", 64, is(k, "aac") ? 1024 : 512, 32, " Kbps"));
	} else if (is(k, "nvenc")) {
		add(pick("rate_control", "Control de frecuencia", R"j([["CBR","Tasa de bits constante"],["CQP","QP constante"],["VBR","Tasa de bits variable"],["lossless","Sin pérdidas"]])j"));
		if (rate)
			add(form::whole("bitrate", "Tasa de bits", 50, 300000, 50, " Kbps"));
		if (rc == "VBR")
			add(form::whole("max_bitrate", "Tasa de bits máxima", 0, 300000, 50, " Kbps"));
		if (rc == "CQP")
			add(form::whole("cqp", "Nivel CQ", 1, is(k, "av1") ? 63 : 51));
		add(form::whole("keyint_sec", "Intervalo de fotogramas clave (segundos, 0 = auto)", 0, 10, 1, " s"));
		add(pick("preset", "Preajuste", R"j([["p1","P1: Más rápido (calidad más baja)"],["p2","P2: Más rápido (menor calidad)"],["p3","P3: Rápido (calidad baja)"],["p4","P4: Medio (calidad media)"],["p5","P5: Lento (buena calidad)"],["p6","P6: Más lento (mejor calidad)"],["p7","P7: Más lento (mejor calidad)"]])j"));
		add(pick("tune", "Ajuste", R"j([["hq","Calidad alta"],["ll","Latencia baja"],["ull","Latencia ultrabaja"]])j"));
		add(pick("multipass", "Modo multipaso", R"j([["disabled","Pase único"],["qres","Dos pasos (resolución de un cuarto)"],["fullres","Dos pasos (resolución completa)"]])j"));
		add(pick("profile", "Perfil", is(k, "h264") ? R"j(["high","main","baseline"])j" : R"j(["main"])j"));
		add(form::toggle("lookahead", "Mirar hacia adelante"));
		add(form::toggle("adaptive_quantization", "Cuantización adaptativa"));
		add(form::whole("bf", "B-Frames", 0, is(k, "h264") ? 4 : 5));
	} else if (is(k, "qsv")) {
		add(pick("rate_control", "Control de la frecuencia", R"j(["CBR","VBR","CQP","ICQ"])j"));
		if (rate)
			add(form::whole("bitrate", "Tasa de bits", 50, 300000, 50, " Kbps"));
		if (rc == "VBR")
			add(form::whole("max_bitrate", "Tasa de bits máxima", 50, 300000, 50, " Kbps"));
		if (rc == "CQP")
			add(form::whole("cqp", "QP", 1, 51));
		if (rc == "ICQ")
			add(form::whole("icq_quality", "Calidad ICQ", 1, 51));
		add(pick("target_usage", "Uso de destino", R"j([["TU1","TU1: El más lento (máxima calidad)"],["TU2","TU2: Más lento"],["TU3","TU3: Lento"],["TU4","TU4: Equilibrado (calidad media)"],["TU5","TU5: Rápido"],["TU6","TU6: Más rápido"],["TU7","TU7: El más rápido (mejor velocidad)"]])j"));
		add(pick("profile", "Perfil", is(k, "hevc") || is(k, "av1") ? R"j(["main"])j" : R"j(["high","main","baseline"])j"));
		add(form::whole("keyint_sec", AUTO_KEY, 0, 20, 1, " s"));
		add(form::whole("bframes", "B-Frames", 0, 3));
	} else if (is(k, "amf")) {
		add(pick("rate_control", "Control de la frecuencia", R"j(["CBR","VBR","CQP"])j"));
		add(rate ? form::whole("bitrate", "Tasa de bits", 50, 100000, 50, " Kbps") : form::whole("cqp", "QP", 0, is(k, "av1") ? 63 : 51));
		add(form::whole("keyint_sec", AUTO_KEY, 0, 10, 1, " s"));
		add(pick("preset", "Preajuste", R"j([["quality","Calidad"],["balanced","Equilibrado"],["speed","Velocidad"]])j"));
		if (is(k, "h264"))
			add(pick("profile", "Perfil", R"j(["high","main","constrained_baseline"])j")), add(form::whole("bf", "B-Frames", 0, 3));
	} else if (is(k, "vaapi")) {
		add(pick("rate_control", "Control de la frecuencia", R"j(["CBR","VBR","CQP"])j"));
		add(rate ? form::whole("bitrate", "Tasa de bits", 50, 300000, 50, " Kbps") : form::whole("qp", "QP", 0, 51));
		if (rc == "VBR")
			add(form::whole("max_bitrate", "Tasa de bits máxima", 0, 300000, 50, " Kbps"));
		add(form::whole("keyint_sec", AUTO_KEY, 0, 20, 1, " s"));
		add(form::whole("bf", "B-Frames", 0, 4));
	} else if (k == "obs_x264") {
		add(pick("rate_control", "Control de la frecuencia", R"j(["CBR","ABR","VBR","CRF"])j"));
		if (rate)
			add(form::whole("bitrate", "Tasa de bits", 50, 10000000, 50, " Kbps"));
		else
			add(form::whole("crf", "CRF", 0, 51));
		if (rate) {
			add(form::toggle("use_bufsize", "Usar tamaño de caché personalizado"));
			if (flag(s, "use_bufsize"))
				add(form::whole("buffer_size", "Tamaño de caché", 0, 10000000, 1, " Kb"));
		}
		add(form::whole("keyint_sec", AUTO_KEY, 0, 20, 1, " s"));
		add(pick("preset", "Perfil de uso de CPU (superior = menos CPU)", R"j(["ultrafast","superfast","veryfast","faster","fast","medium","slow","slower","veryslow","placebo"])j"));
		add(pick("profile", "Perfil", R"j([["","(Ninguno)"],"baseline","main","high"])j"));
		add(pick("tune", "Sintonizar", R"j([["","(Ninguno)"],"film","animation","grain","stillimage","psnr","ssim","fastdecode","zerolatency"])j"));
		add(form::words("x264opts", "Opciones x264 (separadas por espacio)"));
	} else {
		bool svt = is(k, "svt");
		if (is(k, "av1")) {
			add(pick("rate_control", "Control de la frecuencia", R"j(["CBR","CQP","VBR"])j"));
			add(rate ? form::whole("bitrate", "Tasa de bits", 50, 300000, 50, " Kbps") : form::whole("cqp", "Nivel CQ", 0, 63));
			add(form::whole("keyint_sec", AUTO_KEY, 0, 10, 1, " s"));
			add(pick("preset", "Preajuste", svt ? R"j([[6,"Muy lento (6)"],[7,"Lento (7)"],[8,"Equilibrado (8)"],[9,"Rápido (9)"],[10,"Más rápido (10)"],[11,"Muy rápido (11)"],[12,"El más rápido (12)"]])j" : R"j([[7,"Lento (7)"],[8,"Equilibrado (8)"],[9,"Rápido (9)"],[10,"El más rápido (10)"]])j", "entero"));
			add(form::words("ffmpeg_opts", "Opciones de FFmpeg (separadas por espacio)"));
		} else {
			add(form::whole("bitrate", "Tasa de bits", 50, 300000, 50, " Kbps"));
			add(form::whole("keyint_sec", AUTO_KEY, 0, 10, 1, " s"));
		}
	}
	return f;
}
json encoder_defaults(const Str &k)
{
	if (is(k, "nvenc"))
		return {{"bitrate", 6000}, {"max_bitrate", 9000}, {"keyint_sec", 0}, {"cqp", 20}, {"bf", 2}, {"rate_control", "CBR"}, {"preset", "p4"}, {"multipass", "disabled"}, {"tune", "hq"}, {"profile", is(k, "h264") ? "high" : "main"}, {"adaptive_quantization", true}, {"lookahead", false}};
	if (is(k, "qsv"))
		return {{"target_usage", "TU4"}, {"bitrate", 6000}, {"max_bitrate", 9000}, {"profile", is(k, "v2") ? "high" : "main"}, {"rate_control", "CBR"}, {"cqp", 23}, {"icq_quality", 23}, {"keyint_sec", 0}, {"bframes", is(k, "v2") ? 2 : 0}};
	if (is(k, "amf"))
		return {{"bitrate", 6000}, {"cqp", 20}, {"keyint_sec", 0}, {"rate_control", "CBR"}, {"preset", "balanced"}, {"profile", "high"}, {"bf", 0}};
	if (is(k, "vaapi"))
		return {{"bitrate", 6000}, {"max_bitrate", 0}, {"qp", 20}, {"keyint_sec", 0}, {"rate_control", "CBR"}, {"bf", 0}};
	if (k == "obs_x264")
		return {{"bitrate", 6000}, {"use_bufsize", false}, {"buffer_size", 6000}, {"keyint_sec", 0}, {"crf", 23}, {"rate_control", "CBR"}, {"preset", "veryfast"}, {"profile", ""}, {"tune", ""}, {"x264opts", ""}};
	if (is(k, "av1"))
		return {{"bitrate", 6000}, {"keyint_sec", 0}, {"cqp", 50}, {"rate_control", "CBR"}, {"preset", 8}, {"ffmpeg_opts", ""}};
	return is(k, "openh264") ? json{{"bitrate", 6000}, {"keyint_sec", 0}} : json{{"bitrate", 128}};
}
