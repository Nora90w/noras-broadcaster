// El hilo que dibuja a ritmo parejo y entrega cada cuadro a los codificadores.
#include "video.h"
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
extern "C" {
#include <libavutil/hwcontext_d3d11va.h>
}
#endif
extern "C" {
#include <libavutil/imgutils.h>
}

Pace pace;
static std::atomic<bool> alive{true};

Frame new_frame()
{
	return Frame(av_frame_alloc(), [](AVFrame *f) { av_frame_free(&f); });
}
static void to_nv12(Texture &canvas, Texture &y, Texture &uv)
{
	// Al achicar para la salida, primero se suaviza una vez y no en cada plano.
	Draw d{shaders::luma, {&canvas}, Quad::rect(0, 0, float(y.w), float(y.h))};
	d.linear = false, d.blend = Blend::none;
	gpu().target(y);
	gpu().draw(d);
	Draw c{shaders::chroma, {&canvas}, Quad::rect(0, 0, float(uv.w), float(uv.h))};
	c.linear = false, c.blend = Blend::none;
	c.p = {1.f / float(canvas.w), 1.f / float(canvas.h)};
	gpu().target(uv);
	gpu().draw(c);
}
/// El lienzo al tamaño de la salida.
Texture &FeedBase::sized(Texture &canvas)
{
	if (canvas.w == w && canvas.h == h)
		return canvas;
	if (!small)
		small = gpu().create(w, h, Format::bgra, true);
	gpu().target(*small);
	paint(canvas, Quad::rect(0, 0, float(w), float(h)), Blend::none, canvas.w > w * 3 / 2 ? Scaling::area : Scaling::bicubic, 1, true);
	return *small;
}
void FeedBase::deliver(const Frame &f, uint64_t ts)
{
	std::lock_guard<std::mutex> l(lock);
	for (auto *e : encoders)
		e->push(f, ts);
}

/// Pasa por la RAM: sirve para cualquier codificador.
class RamFeed : public FeedBase {
public:
	RamFeed(int W, int H)
	{
		w = W, h = H;
		y = gpu().create(w, h, Format::r8, true), uv = gpu().create(w / 2, h / 2, Format::rg8, true);
		for (Slot &s : slots)
			s.y = gpu().readback(w, h, Format::r8), s.uv = gpu().readback(w / 2, h / 2, Format::rg8);
		pool = av_buffer_pool_init(size_t(w) * h * 3 / 2 + 64, nullptr);
	}
	~RamFeed() override { av_buffer_pool_uninit(&pool); }
	bool full() override
	{
		// La copia de hace dos cuadros casi siempre terminó: leerla no frena a la tarjeta. Si un juego la tiene ocupada tarda más,
		// y se deja para el cuadro siguiente: esperarla detenía la vista previa y las órdenes de la ventana.
		while (int(count - done) >= 2 && slots[done % SLOTS].uv->ready())
			collect();
		return int(count - done) >= SLOTS;
	}
	void draw(Texture &canvas, uint64_t ts, uint64_t mark) override
	{
		if (!mark || mark != drawn)
			to_nv12(sized(canvas), *y, *uv), drawn = mark;
		Slot &s = slots[count++ % SLOTS];
		s.y->copy(*y), s.uv->copy(*uv), s.ts = ts;
	}

private:
	static constexpr int SLOTS = 5;
	struct Slot {
		std::unique_ptr<Readback> y, uv;
		uint64_t ts = 0;
	};
	void collect()
	{
		Slot &s = slots[done++ % SLOTS];
		Frame f = new_frame();
		f->buf[0] = av_buffer_pool_get(pool);
		if (!f->buf[0])
			return;
		f->format = AV_PIX_FMT_NV12, f->width = w, f->height = h;
		f->data[0] = f->buf[0]->data, f->data[1] = f->data[0] + size_t(w) * h;
		f->linesize[0] = f->linesize[1] = w;
		int from = 0;
		bool ok = true;
		if (const uint8_t *p = s.y->map(from)) {
			av_image_copy_plane(f->data[0], w, p, from, w, h);
			s.y->unmap();
		} else
			ok = false;
		if (const uint8_t *p = s.uv->map(from)) {
			av_image_copy_plane(f->data[1], w, p, from, w, h / 2);
			s.uv->unmap();
		} else
			ok = false;
		if (ok)
			deliver(f, s.ts);
	}
	Tex y, uv;
	Slot slots[SLOTS];
	uint64_t count = 0, done = 0;
	AVBufferPool *pool;
};

#ifdef _WIN32
using Microsoft::WRL::ComPtr;
/// El cuadro nunca sale de la tarjeta: la conversión escribe en la textura que lee el codificador.
class CardFeed : public FeedBase {
public:
	/// `shared`: otro acceso a la misma tarjeta puede leer los cuadros.
	static std::shared_ptr<CardFeed> open(int w, int h, bool shared)
	{
		auto f = std::make_shared<CardFeed>();
		f->w = w, f->h = h, f->card = true;
		auto *dev = static_cast<ID3D11Device *>(gpu().device());
		AVBufferRef *d = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
		auto *hw = static_cast<AVD3D11VADeviceContext *>(reinterpret_cast<AVHWDeviceContext *>(d->data)->hwctx);
		dev->AddRef();
		hw->device = dev;
		hw->lock = [](void *) { gpu().enter(); };
		hw->unlock = [](void *) { gpu().leave(); };
		if (av_hwdevice_ctx_init(d) < 0) {
			av_buffer_unref(&d);
			return nullptr;
		}
		f->frames = av_hwframe_ctx_alloc(d);
		av_buffer_unref(&d);
		auto *c = reinterpret_cast<AVHWFramesContext *>(f->frames->data);
		c->format = AV_PIX_FMT_D3D11, c->sw_format = AV_PIX_FMT_NV12, c->width = w, c->height = h;
		auto *x = static_cast<AVD3D11VAFramesContext *>(c->hwctx);
		x->BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		x->MiscFlags = shared ? D3D11_RESOURCE_MISC_SHARED : 0;
		if (av_hwframe_ctx_init(f->frames) < 0)
			return nullptr;
		// Se prueba un cuadro ahora: algunas tarjetas no dejan dibujar en NV12.
		Frame t = new_frame();
		if (av_hwframe_get_buffer(f->frames, t.get(), 0) < 0 || !f->views(t.get()))
			return nullptr;
		return f;
	}
	~CardFeed() override { av_buffer_unref(&frames); }
	void draw(Texture &canvas, uint64_t ts, uint64_t mark) override
	{
		// Nada se movió: el codificador recibe el mismo cuadro.
		if (mark && mark == drawn && latest)
			return deliver(latest, ts);
		Frame f = new_frame();
		if (av_hwframe_get_buffer(frames, f.get(), 0) < 0)
			return;
		Planes *p = views(f.get());
		if (!p)
			return;
		to_nv12(sized(canvas), *p->y, *p->uv);
		f->opaque = reinterpret_cast<void *>(uintptr_t(mark_drawn()));
		gpu().flush();
		latest = f, drawn = mark;
		deliver(f, ts);
	}
	AVBufferRef *frames = nullptr;

private:
	struct Planes {
		Tex y, uv;
	};
	Planes *views(AVFrame *f)
	{
		auto [i, fresh] = known.try_emplace(f->data[0]);
		if (fresh) {
			i->second.y = plane_of(f->data[0], w, h, Format::r8);
			i->second.uv = plane_of(f->data[0], w / 2, h / 2, Format::rg8);
		}
		return i->second.y && i->second.uv ? &i->second : nullptr;
	}
	std::map<void *, Planes> known;
	Frame latest;
};
AVBufferRef *card_frames(const FeedBase &f) { return f.card ? static_cast<const CardFeed &>(f).frames : nullptr; }
#else
AVBufferRef *card_frames(const FeedBase &) { return nullptr; }
#endif

std::shared_ptr<FeedBase> feed_for(Canvas &c, int w, int h, bool card)
{
	Using u;
	std::erase_if(c.feeds, [](auto &f) { return !f->users; });
	for (auto &f : c.feeds)
		if (auto b = std::static_pointer_cast<FeedBase>(f); b->w == w && b->h == h && b->card == card)
			return b;
	std::shared_ptr<FeedBase> f;
	if (card) {
#ifdef _WIN32
		if (!(f = CardFeed::open(w, h, true)))
			f = CardFeed::open(w, h, false);
#endif
	} else
		f = std::make_shared<RamFeed>(w, h);
	if (f)
		c.feeds.push_back(f);
	return f;
}

void run_video()
{
	name_thread("nora-video");
#ifdef _WIN32
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
	const uint64_t began = now_ns();
	uint64_t start = began, n = 0, second = start, drawn = 0;
	uint64_t fps = uint64_t(world.fps), den = uint64_t(world.den);
	double spent = 0;
	uint64_t active = start;
	bool resting = false;
	uint64_t checked = start;
	while (alive) {
		if (uint64_t t = now_ns(); t - checked > SEC / 2) {
			checked = t;
			Using u;
			static const char *test = getenv("NORA_PRUEBA_TARJETA"); // segundos hasta fingir que se reinicia
			if (gpu().lost() || (test && t - began > uint64_t(atoi(test)) * SEC))
				// La app abre otro motor con el controlador nuevo y sigue con lo que estaba en marcha. Los archivos a medias se pueden ver.
				_Exit(CARD_LOST);
		}
		if (fps != uint64_t(world.fps) || den != uint64_t(world.den))
			fps = uint64_t(world.fps), den = uint64_t(world.den), start = now_ns(), n = 0;
		uint64_t due = start + n * SEC * den / fps;
		// Atrasado no hay espera, y sin una pausa las órdenes de la ventana nunca encuentran un hueco: mover algo se trababa.
		if (now_ns() >= due)
			sleep_ms(1);
		sleep_until(due);
		uint64_t now = now_ns(), missed = (now - std::min(now, due)) * fps / (SEC * den);
		bool busy = false, watched = previews_seen();
		if (missed) {
			n += missed;
			due = start + n * SEC * den / fps;
		}
		{
			std::lock_guard<std::recursive_mutex> l(world.lock);
			mix_scenes(now);
			for (auto &[_, c] : world.canvases)
				for (auto &f : c.feeds)
					busy |= f->users > 0;
			if (busy || watched) {
				uint64_t t = now_ns();
				Using u;
				world.frame++;
				for (auto &[_, c] : world.canvases) {
					std::erase_if(c.feeds, [](auto &f) { return !f->users; });
					for (auto &f : c.feeds)
					{
						if (f->full()) {
							pace.late++;
							continue;
						}
						Texture &image = render(c, due);
						f->draw(image, due, c.mark);
					}
				}
				if (watched)
					draw_views(due);
				// Medio segundo sin que nadie la mire, y la captura descansa.
				for (auto &[_, s] : world.sources)
					if (s.shown && !s.global && s.frame + fps / den / 2 < world.frame) {
						s.shown = false, s.shot = {};
						s.source->shown(false);
					}
				gpu().flush();
				spent = spent * 0.95 + double(now_ns() - t) / 1e6 * 0.05;
				drawn++;
				pace.frames++;
				pace.late += missed;
			}
		}
		if (now - second >= SEC) {
			pace.fps = double(drawn) * 1e9 / double(now - second), pace.ms = spent;
			drawn = 0, second = now;
		}
		if (busy || watched)
			active = now, resting = false;
		// Sin nadie mirando y nada en marcha, el motor duerme, y a los tres segundos suelta su memoria de video.
		if (!busy && !watched) {
			if (!resting && now_ns() - active > 3 * SEC) {
				resting = true;
				std::lock_guard<std::recursive_mutex> l(world.lock);
				Using u;
				for (auto &[_, c] : world.canvases)
					std::erase_if(c.feeds, [](auto &f) { return !f->users; }), c.image = c.a = c.b = nullptr;
				for (auto &[_, s] : world.scenes)
					s.target = nullptr;
				for (auto &[_, s] : world.sources)
					if (s.shown && !s.global) {
						s.shown = false, s.shot = {};
						s.source->shown(false);
					}
				gpu().rest();
			}
			sleep_ms(50);
			start = now_ns(), n = 0;
			continue;
		}
		// Solo para mirar la vista previa bastan unos 60 por segundo.
		n += busy ? 1 : std::max<uint64_t>(1, fps / den / 60);
	}
}
void stop_video() { alive = false; }
