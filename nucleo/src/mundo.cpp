// Convierte el documento de estado en fuentes, escenas y lienzos, y los dibuja.
#include "nucleo.h"
#include "efectos.h"
#include "sonido.h"
#include <algorithm>
#include <cstring>

World world;

std::vector<Kind> &kinds()
{
	static std::vector<Kind> all;
	return all;
}
Kind *kind_of(const Str &id)
{
	for (Kind &k : kinds())
		if (k.id == id)
			return &k;
	// Un documento puede traer el nombre sin versión, como «text_ft2_source».
	for (Kind &k : kinds())
		if (k.base == id)
			return &k;
	return nullptr;
}
Canvas &canvas_of(const Str &id)
{
	auto c = world.canvases.find(id);
	if (c == world.canvases.end())
		throw Problem{"Ese lienzo no existe."};
	return c->second;
}
Used *find_source(const Str &id)
{
	auto o = world.same.find(id);
	auto s = world.sources.find(o == world.same.end() ? id : o->second);
	return s == world.sources.end() ? nullptr : &s->second;
}

// ---- Del documento a las piezas
static void apply_canvases(const json &state)
{
	int fps = std::max(1, whole(state, "fps", 60)), den = std::max(1, whole(state, "fps_den", 1));
	if (fps / den > MAX_FPS || fps < den)
		throw Problem{"Los fotogramas por segundo van de 1 a 1000."};
	std::set<Str> keep;
	bool first = true;
	for (const json &d : list(state, "lienzos")) {
		Str id = text(d, "id");
		int w = std::clamp(whole(d, "w", 1920), 64, 8192) & ~1, h = std::clamp(whole(d, "h", 1080), 64, 8192) & ~1;
		bool main = first;
		first = false;
		// Un lienzo apagado no se dibuja ni ocupa memoria de video.
		if (!main && !flag(d, "on", true))
			continue;
		if (main)
			world.main = id;
		keep.insert(id);
		Canvas &c = world.canvases[id];
		if (c.w == w && c.h == h && fps == world.fps && den == world.den)
			continue;
		if (any_output())
			throw Problem{"Detén la transmisión y la grabación para cambiar el tamaño o los fotogramas."};
		c.id = id, c.w = w, c.h = h;
		c.image = c.a = c.b = nullptr;
		c.feeds.clear();
	}
	world.fps = fps, world.den = den;
	for (auto it = world.canvases.begin(); it != world.canvases.end();) {
		if (keep.count(it->first)) {
			++it;
			continue;
		}
		if (any_output())
			throw Problem{"Detén la transmisión y la grabación para quitar un lienzo."};
		std::erase_if(world.scenes, [&](auto &s) { return s.second.canvas == it->first; });
		it = world.canvases.erase(it);
	}
}

/// Dos capturas iguales, como las de una escena duplicada o las de horizontal y vertical, son una sola por dentro.
static Str capture_key(const Str &kind, const json &d)
{
	static const std::set<Str> SHARED = {"game_capture", "window_capture", "monitor_capture", "xshm_input", "xshm_input_v2", "xcomposite_input"};
	if (!SHARED.count(kind))
		return "";
	return kind + object(d, "ajustes").dump() + object(d, "audio").dump() + list(d, "filtros").dump();
}

static void apply_sources(const json &state)
{
	std::set<Str> keep;
	std::map<Str, Str> captures, same;
	for (const json &d : list(state, "fuentes")) {
		Str id = text(d, "id"), name = text(d, "nombre", id.c_str());
		Kind *k = kind_of(text(d, "tipo"));
		if (!k) {
			if (!world.sources.count(id))
				event("aviso", {{"fuente", id}, {"texto", "No pude crear «" + name + "» en este equipo."}});
			keep.insert(id);
			world.sources.try_emplace(id);
			continue;
		}
		if (Str c = capture_key(k->id, d); !c.empty()) {
			auto [first, own] = captures.try_emplace(c, id);
			if (!own) {
				same[id] = first->second;
				continue;
			}
		}
		keep.insert(id);
		Used &u = world.sources[id];
		json settings = k->defaults;
		settings.update(object(d, "ajustes"));
		Str key = settings.dump();
		if (!u.source || u.source->kind != k->id) {
			std::shared_ptr<Source> s = k->make();
			s->id = id, s->kind = k->id, s->name = name, s->settings = settings;
			if (k->audio)
				s->line = std::make_shared<Line>();
			u = {};
			u.source = s;
			s->update();
		} else {
			u.source->name = name;
			if (u.settings != key) {
				u.source->settings = settings;
				u.source->update();
			}
		}
		u.settings = key;
		u.global = flag(d, "global");
		if (u.global && !u.shown)
			u.shown = true, u.source->shown(true);
		apply_filters(u, list(d, "filtros"));
		if (k->audio)
			apply_audio(id, *u.source, object(d, "audio"), flag(d, "global"));
	}
	world.same = std::move(same);
	std::erase_if(world.sources, [&](auto &s) { return !keep.count(s.first); });
}

static void apply_scenes(const json &state)
{
	static const std::map<Str, Item::Fit> FIT = {{"dentro", Item::Fit::inside}, {"llenar", Item::Fit::fill}, {"estirar", Item::Fit::stretch}, {"original", Item::Fit::original}};
	static const std::map<Str, Blend> BLEND = {{"normal", Blend::normal}, {"sumar", Blend::add}, {"restar", Blend::subtract}, {"trama", Blend::screen}, {"multiplicar", Blend::multiply}, {"aclarar", Blend::lighten},
		{"oscurecer", Blend::darken}};
	static const std::map<Str, Scaling> SCALE = {{"auto", Scaling::automatic}, {"punto", Scaling::point}, {"bilineal", Scaling::linear}, {"bicubico", Scaling::bicubic}, {"lanczos", Scaling::lanczos}, {"area", Scaling::area}};
	auto pick = [](auto &map, const Str &k, auto def) {
		auto i = map.find(k);
		return i == map.end() ? def : i->second;
	};
	std::set<Str> keep;
	for (const json &d : list(state, "escenas")) {
		Str id = text(d, "id"), canvas = text(d, "lienzo");
		if (!world.canvases.count(canvas))
			continue;
		keep.insert(id);
		Scene &s = world.scenes[id];
		s.canvas = canvas;
		s.items.clear();
		for (const json &i : list(d, "elementos")) {
			if (!flag(i, "on", true))
				continue;
			Item x;
			x.id = text(i, "id"), x.from = text(i, "fuente");
			x.x = num(i, "x"), x.y = num(i, "y"), x.w = std::max(1.0, num(i, "w", 100)), x.h = std::max(1.0, num(i, "h", 100)), x.turn = num(i, "giro");
			x.left = whole(i, "izq"), x.top = whole(i, "arr"), x.right = whole(i, "der"), x.bottom = whole(i, "aba");
			x.mirror = flag(i, "espejo"), x.upside = flag(i, "volteo");
			x.fit = pick(FIT, text(i, "encaje"), Item::Fit::inside);
			x.blend = pick(BLEND, text(i, "mezcla"), Blend::normal);
			x.scaling = pick(SCALE, text(i, "escala"), Scaling::automatic);
			s.items.push_back(x);
		}
	}
	std::erase_if(world.scenes, [&](auto &s) { return !keep.count(s.first); });
}

void show_scene(const Str &canvas, const Str &scene, int ms)
{
	Canvas &c = canvas_of(canvas);
	auto s = world.scenes.find(scene);
	if (s == world.scenes.end() || s->second.canvas != canvas)
		throw Problem{"Esa escena no existe."};
	if (c.scene == scene)
		return;
	c.before = ms > 0 && world.scenes.count(c.scene) && text(world.transition, "tipo") != "cut_transition" ? c.scene : "";
	c.scene = scene, c.since = now_ns(), c.ms = ms;
	if (!c.before.empty())
		transition_started(c);
}

void apply_state(const json &state)
{
	gaming = flag(state, "juego");
	world.smooth = flag(state, "suave");
	apply_canvases(state);
	apply_sources(state);
	apply_scenes(state);
	world.transition = object(state, "transicion");
	for (const json &d : list(state, "lienzos")) {
		Str id = text(d, "id"), scene = text(d, "escena");
		auto c = world.canvases.find(id);
		if (c != world.canvases.end() && world.scenes.count(scene) && c->second.scene != scene)
			show_scene(id, scene, whole(world.transition, "ms", 300));
	}
}

// ---- Sonido
static void hear(const Str &scene, float level, std::map<Line *, float> &levels)
{
	auto s = world.scenes.find(scene);
	if (s == world.scenes.end() || s->second.busy || level <= 0)
		return;
	s->second.busy = true;
	for (const Item &i : s->second.items)
		if (Used *u = find_source(i.from)) {
			if (u->source && u->source->line) {
				float &l = levels[u->source->line.get()];
				l = std::max(l, level);
			}
		} else
			hear(i.from, level, levels);
	s->second.busy = false;
}
/// Suena lo que está en la escena de cada lienzo. En una transición, una sube mientras la otra baja.
void mix_scenes(uint64_t now)
{
	std::map<Line *, float> levels;
	for (auto &[_, c] : world.canvases) {
		float off = 0, t = c.before.empty() ? 1 : transition_sound(c, now, off);
		hear(c.scene, t, levels);
		hear(c.before, off, levels);
	}
	for (auto &[_, u] : world.sources)
		if (u.source && u.source->line) {
			auto l = levels.find(u.source->line.get());
			u.source->line->level = l == levels.end() ? 0 : l->second;
		}
}

// ---- Dibujo
uint64_t new_mark()
{
	static std::atomic<uint64_t> n{0};
	return ++n;
}
static uint64_t stir(uint64_t h, uint64_t v)
{
	h = (h ^ v) * 0x9E3779B97F4A7C15ull;
	return h ^ (h >> 29);
}
static uint64_t stir(uint64_t h, double v)
{
	uint64_t n;
	memcpy(&n, &v, sizeof n);
	return stir(h, n);
}
static Shot look(Used &u, uint64_t now)
{
	if (!u.source)
		return {};
	if (u.frame != world.frame) {
		if (!u.shown) {
			u.shown = true;
			u.source->shown(true);
		}
		u.frame = world.frame;
		Shot s = u.source->shoot(now);
		u.shot = s ? apply_effects(u, s, now) : s;
	}
	return u.shot;
}
static Shot look_scene(const Str &id, uint64_t now);

static void draw_item(const Item &i, uint64_t now)
{
	Shot s;
	if (Used *u = find_source(i.from))
		s = look(*u, now);
	else if (world.scenes.count(i.from))
		s = look_scene(i.from, now);
	if (!s)
		return;
	double sw = s.tex->w, sh = s.tex->h, left = std::max(0, i.left), top = std::max(0, i.top), cw = sw - left - std::max(0, i.right), ch = sh - top - std::max(0, i.bottom);
	if (cw < 1 || ch < 1)
		return;
	double w = i.w, h = i.h;
	double k = std::min(i.w / cw, i.h / ch);
	switch (i.fit) {
	case Item::Fit::stretch: break;
	case Item::Fit::original: k = std::min(k, 1.0); [[fallthrough]];
	case Item::Fit::inside: w = cw * k, h = ch * k; break;
	case Item::Fit::fill: {
		// Sobra por un lado: se recorta parejo.
		double big = std::max(i.w / cw, i.h / ch), vw = i.w / big, vh = i.h / big;
		left += (cw - vw) / 2, top += (ch - vh) / 2, cw = vw, ch = vh;
	}
	}
	double cx = i.x + i.w / 2, cy = i.y + i.h / 2;
	float u0 = float(left / sw), v0 = float(top / sh), u1 = float((left + cw) / sw), v1 = float((top + ch) / sh);
	if (i.mirror)
		std::swap(u0, u1);
	if (i.upside)
		std::swap(v0, v1);
	Quad q;
	if (i.turn == 0) {
		// Sin giro, los bordes caen en puntos enteros y la imagen queda nítida.
		double x = std::round(cx - w / 2), y = std::round(cy - h / 2);
		q = Quad::rect(float(x), float(y), float(std::round(w)), float(std::round(h)), u0, v0, u1, v1);
	} else {
		q = Quad::rect(0, 0, 0, 0, u0, v0, u1, v1);
		double a = i.turn * M_PI / 180, co = std::cos(a), si = std::sin(a);
		for (int n = 0; n < 4; n++) {
			double x = (n & 1 ? w : -w) / 2, y = (n & 2 ? h : -h) / 2;
			q.xy[n][0] = float(cx + x * co - y * si), q.xy[n][1] = float(cy + x * si + y * co);
		}
	}
	// Al dibujar una escena de adentro o un filtro, el destino cambió: se vuelve a apuntar en `draw_scene`.
	paint(*s.tex, q, i.blend, i.scaling, 1, s.solid);
}
/// `mark`: la de lo que ya hay en `to`. Si todo sigue igual, no se toca.
static void draw_scene(Scene &s, Texture &to, const Color &back, uint64_t now, uint64_t &mark)
{
	// Primero se prepara todo lo que necesita su propio destino; después se dibuja de corrido.
	uint64_t all = stir(uint64_t(to.w) << 32 | uint64_t(to.h), uint64_t(reinterpret_cast<uintptr_t>(&to)));
	bool known = true;
	for (const Item &i : s.items) {
		Shot x;
		if (Used *u = find_source(i.from))
			x = look(*u, now);
		else if (world.scenes.count(i.from))
			x = look_scene(i.from, now);
		known &= !x || x.mark;
		all = stir(all, x ? x.mark : 0);
		for (double v : {i.x, i.y, i.w, i.h, i.turn})
			all = stir(all, v);
		for (int v : {i.left, i.top, i.right, i.bottom, int(i.fit), int(i.mirror), int(i.upside), int(i.blend), int(i.scaling)})
			all = stir(all, uint64_t(int64_t(v)));
	}
	if (known && all == mark)
		return;
	mark = known ? all : 0;
	gpu().target(to, &back);
	for (const Item &i : s.items)
		draw_item(i, now);
}
static Shot look_scene(const Str &id, uint64_t now)
{
	Scene &s = world.scenes[id];
	auto c = world.canvases.find(s.canvas);
	// Una escena que termina dentro de sí misma no se dibuja otra vez.
	if (s.busy || c == world.canvases.end())
		return {};
	if (s.frame != world.frame) {
		s.busy = true;
		if (!s.target || s.target->w != c->second.w || s.target->h != c->second.h)
			s.target = gpu().create(c->second.w, c->second.h, Format::bgra, true), s.mark = 0;
		if (s.target)
			draw_scene(s, *s.target, {0, 0, 0, 0}, now, s.mark);
		s.frame = world.frame;
		s.busy = false;
	}
	return {s.target, false, s.mark};
}
Tex render_scene(const Str &id, uint64_t now)
{
	return world.scenes.count(id) ? look_scene(id, now).tex : nullptr;
}
Texture &render(Canvas &c, uint64_t now)
{
	auto fresh = [&](Tex &t) -> Texture & {
		if (!t)
			t = gpu().create(c.w, c.h, Format::bgra, true), c.mark = 0;
		return *t;
	};
	Texture &out = fresh(c.image);
	if (c.frame == world.frame)
		return out;
	c.frame = world.frame;
	const Color black = {0, 0, 0, 1};
	auto to = world.scenes.find(c.scene), from = world.scenes.find(c.before);
	double t = c.ms > 0 ? double(now - std::min(now, c.since)) / 1e6 / c.ms : 1;
	if (!c.before.empty() && (transition_ended(c, t) || from == world.scenes.end())) {
		c.before.clear();
		c.a = c.b = nullptr;
	}
	if (to == world.scenes.end())
		gpu().target(out, &black), c.mark = 0;
	else if (c.before.empty())
		draw_scene(to->second, out, black, now, c.mark);
	else {
		uint64_t none = 0;
		draw_scene(from->second, fresh(c.a), black, now, none);
		none = 0;
		draw_scene(to->second, fresh(c.b), black, now, none);
		c.mark = 0;
		draw_transition(c, out, *c.a, *c.b, float(std::clamp(t, 0.0, 1.0)), now);
	}
	return out;
}
