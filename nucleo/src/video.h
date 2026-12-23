#pragma once
#include "nucleo.h"

#include "directo.h"
class VideoEncoder;
class FeedBase : public Feed {
public:
	std::mutex lock;
	std::vector<VideoEncoder *> encoders;
	bool card = false; // los cuadros se quedan en la tarjeta

protected:
	Texture &sized(Texture &canvas);
	void deliver(const Frame &f, uint64_t ts);
	Tex small;
	uint64_t drawn = 0; // la marca del último cuadro
};
class VideoEncoder : public Encoder {
public:
	~VideoEncoder() override;
	void push(const Frame &f, uint64_t ts);
	bool open(Canvas &c, const Str &kind, int w, int h, int divide, const json &settings, Str &why);
	std::atomic<uint64_t> count{0};

private:
	void run();
	void start(const std::shared_ptr<FeedBase> &f);
	bool encode(const Frame &f, int64_t index);
	std::shared_ptr<FeedBase> feed;
	Frame before; // el último cuadro comprimido
	std::mutex queue_lock;
	std::condition_variable news;
	std::deque<std::pair<Frame, uint64_t>> queue;
	std::thread thread;
	bool alive = true;
	int fps = 60, den = 1, divide = 1;
	uint64_t first = 0;
	int64_t last = -1;
	AVBufferRef *vaapi = nullptr;
	std::unique_ptr<Direct> direct;
	void hand(const std::shared_ptr<AVPacket> &p);
};
std::shared_ptr<FeedBase> feed_for(Canvas &c, int w, int h, bool card);
AVBufferRef *card_frames(const FeedBase &f);
#ifdef _WIN32
/// Un plano de una textura NV12 como destino para dibujar.
Tex plane_of(void *texture, int w, int h, Format f);
/// Una textura que también puede escribir otro acceso a la misma tarjeta.
Tex shared_texture(int w, int h, Format f, void **handle);
/// Marca lo dibujado hasta ahora. Devuelve su número, o 0 si este Windows no lo permite. Con la tarjeta en uso.
uint64_t mark_drawn();
/// Espera a que la tarjeta termine lo dibujado hasta esa marca. No ocupa la tarjeta ni el procesador.
bool wait_drawn(uint64_t mark);
#endif
