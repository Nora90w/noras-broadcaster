// Galería: muestra varias imágenes por turno. Guarda en la tarjeta solo la que se ve, la anterior y la que sigue.
#include "imagenes.h"
#include <algorithm>
#include <filesystem>
#include <random>
namespace {
Shader blend_two{"galeria", R"(
float4 paint(float2 uv) {
	float2 a = uv + p[0].zw * p[0].x, b = uv - p[0].zw * (1.0 - p[0].x);
	float4 x = TEX(0, (a - p[1].zw) / p[1].xy), y = TEX(1, (b - p[2].zw) / p[2].xy);
	float2 u = (a - p[1].zw) / p[1].xy, v = (b - p[2].zw) / p[2].xy;
	if (u.x < 0.0 || u.y < 0.0 || u.x > 1.0 || u.y > 1.0) x = float4(0.0, 0.0, 0.0, 0.0);
	if (v.x < 0.0 || v.y < 0.0 || v.x > 1.0 || v.y > 1.0) y = float4(0.0, 0.0, 0.0, 0.0);
	if (p[0].y < 0.5) return lerp(x, y, p[0].x);
	if (p[0].y < 1.5) return x + y;
	return y + TEX(0, (uv - p[1].zw) / p[1].xy) * (1.0 - y.a);
})", {}};
class Slides : public Source {
	std::vector<Str> files;
	std::map<size_t, Tex> held;
	Tex out;
	size_t at = 0, before = 0;
	uint64_t since = 0, paused = 0;
	bool turning = false, ended = false, watched = false;
	std::mt19937 dice{std::random_device{}()};
	void update() override
	{
		files.clear(), held.clear();
		for (const json &f : list(settings, "files")) {
			Str p = f.is_string() ? f.get<Str>() : text(f, "value");
			std::filesystem::path path(std::u8string(p.begin(), p.end()));
			std::error_code e;
			if (!std::filesystem::is_directory(path, e)) {
				files.push_back(p);
				continue;
			}
			std::vector<Str> all;
			for (auto &x : std::filesystem::directory_iterator(path, e)) {
				Str ext = x.path().extension().string();
				std::transform(ext.begin(), ext.end(), ext.begin(), [](char c) { return char(tolower(c)); });
				if (std::set<Str>{".bmp", ".tga", ".png", ".jpeg", ".jpg", ".gif", ".webp"}.count(ext)) {
					auto u = x.path().u8string();
					all.emplace_back(u.begin(), u.end());
				}
			}
			std::sort(all.begin(), all.end());
			files.insert(files.end(), all.begin(), all.end());
		}
		at = before = 0, since = 0, turning = ended = false;
		if (text(settings, "playback_mode", "loop") == "random" && !files.empty())
			at = dice() % files.size();
		size();
	}
	void size()
	{
		int W = 1920, H = 1080;
		if (sscanf(text(settings, "use_custom_size", "1920x1080").c_str(), "%dx%d", &W, &H) != 2) {
			int a = 0, b = 0;
			if (sscanf(text(settings, "use_custom_size").c_str(), "%d:%d", &a, &b) == 2 && a > 0 && b > 0)
				W = 1080 * a / b, H = 1080;
		}
		w = std::clamp(W, 1, 8192), h = std::clamp(H, 1, 8192);
	}
	void shown(bool on) override
	{
		Str how = text(settings, "playback_behavior", "always_play");
		uint64_t now = now_ns();
		if (!on)
			paused = now;
		else if (paused && how == "stop_restart")
			at = before = 0, since = now, turning = ended = false;
		else if (paused && how == "pause_unpause")
			since += now - paused;
		if (on)
			paused = 0;
	}
	void go(int64_t n, uint64_t now)
	{
		if (files.empty())
			return;
		int64_t total = int64_t(files.size());
		before = at, at = size_t(((int64_t(at) + n) % total + total) % total);
		since = now, turning = before != at, ended = false;
	}
	void press(const Str &k) override
	{
		if (k == "siguiente")
			go(1, now_ns());
		else if (k == "anterior")
			go(-1, now_ns());
	}
	Tex hold(size_t i)
	{
		auto [x, fresh] = held.try_emplace(i);
		if (fresh) {
			Picture p;
			Str why;
			if (load_picture(files[i], p, why, 1))
				x->second = gpu().create(p.w, p.h, Format::bgra, false, p.frames[0].data(), p.w * 4);
		}
		return x->second;
	}
	Shot shoot(uint64_t now) override
	{
		if (files.empty())
			return {};
		if (!since)
			since = now;
		Str mode = text(settings, "playback_mode", "loop"), way = text(settings, "transition", "fade");
		uint64_t still = uint64_t(std::max(50, whole(settings, "slide_time", 2000))) * 1000000, move = way == "cut" ? 0 : uint64_t(std::max(0, whole(settings, "transition_speed", 700))) * 1000000;
		if (turning && now - since >= move)
			turning = false;
		if (!turning && !ended && text(settings, "slide_mode", "mode_auto") == "mode_auto" && now - since >= still + (before != at ? move : 0)) {
			if (mode == "once" && at + 1 >= files.size())
				ended = true;
			else if (files.size() > 1)
				go(mode == "random" ? int64_t(1 + dice() % (files.size() - 1)) : 1, now), turning = move > 0;
		}
		if (ended && flag(settings, "hide"))
			return {};
		std::erase_if(held, [&](auto &x) { return x.first != at && x.first != before && x.first != (at + 1) % files.size(); });
		Tex a = turning ? hold(before) : nullptr, b = hold(at);
		if (!b)
			return {};
		if (!out || out->w != w || out->h != h)
			out = gpu().create(w, h, Format::bgra, true);
		if (!out)
			return {};
		// Cada imagen entera y centrada.
		auto place = [&](const Texture &t, Params &p, size_t i) {
			float k = std::min(float(w) / float(t.w), float(h) / float(t.h)), W = float(t.w) * k / float(w), H = float(t.h) * k / float(h);
			p[i] = W, p[i + 1] = H, p[i + 2] = (1 - W) / 2, p[i + 3] = (1 - H) / 2;
		};
		Color none = {0, 0, 0, 0};
		gpu().target(*out, &none);
		Params p = {};
		if (a) {
			float t = float(now - since) / float(move);
			p[0] = t, p[1] = way == "slide" ? 1.f : way == "swipe" ? 2.f : 0.f;
			if (way != "fade")
				p[2] = 1;
			place(*a, p, 4), place(*b, p, 8);
			Draw d{blend_two, {a.get(), b.get()}, Quad::rect(0, 0, float(w), float(h))};
			d.p = p, d.blend = Blend::none;
			gpu().draw(d);
		} else {
			place(*b, p, 0);
			paint(*b, Quad::rect(p[2] * float(w), p[3] * float(h), p[0] * float(w), p[1] * float(h)), Blend::none, Scaling::automatic);
		}
		return {out, false};
	}
};
json opts(const char *pairs)
{
	json o = json::array();
	for (const json &p : json::parse(pairs))
		o.push_back(form::option(p[1].get<Str>(), p[0]));
	return o;
}
Register slides({"slideshow_v2", "slideshow", "Galería de imágenes", true, false, false,
	{{"transition", "fade"}, {"slide_time", 2000}, {"transition_speed", 700}, {"use_custom_size", "1920x1080"}, {"playback_behavior", "always_play"}, {"slide_mode", "mode_auto"}, {"playback_mode", "loop"}, {"hide", false}},
	[](const json &s, Source *) {
		json f = json::array({form::choice("playback_behavior", "Comportamiento de visibilidad", opts(R"j([["always_play","Reproducir siempre incluso cuando no sea visible"],["stop_restart","Detener cuando no sea visible, reiniciar cuando sea visible"],["pause_unpause","Pausar cuando no sea visible, reanudar cuando sea visible"]])j")),
			form::choice("slide_mode", "Modo de diapositivas", opts(R"j([["mode_auto","Automático"],["mode_manual","Manual"]])j"))});
		if (text(s, "slide_mode") == "mode_manual")
			f.push_back(form::button("anterior", "Anterior")), f.push_back(form::button("siguiente", "Siguiente"));
		for (json x : {form::choice("transition", "Transición", opts(R"j([["cut","Corte"],["fade","Desvanecimiento"],["swipe","Deslizar"],["slide","Diapositiva"]])j")), form::whole("slide_time", "Tiempo entre diapositivas", 50, 3600000, 50, " ms"), form::whole("transition_speed", "Velocidad de transición", 0, 3600000, 50, " ms"),
				 form::choice("playback_mode", "Modo de reproducción", opts(R"j([["once","Una vez"],["loop","Bucle"],["random","Aleatorio"]])j")), form::toggle("hide", "Ocultar cuando se acabe la presentación"),
				 form::choice("use_custom_size", "Relación de aspecto", opts(R"j([["1920x1080","1920x1080"],["1080x1920","1080x1920"],["16:9","16:9"],["4:3","4:3"],["1:1","1:1"],["9:16","9:16"]])j"), "texto", true), form::files("files", "Archivo de imagen", "Imágenes (*.bmp *.tga *.png *.jpeg *.jpg *.jxr *.gif *.webp)")})
			f.push_back(x);
		return f;
	},
	maker<Slides>()});
}
