// Envío por RTMP y RTMPS, con retraso. Una sola cola para todos los destinos con el mismo codificador.
#include "salidas.h"
#include "cola.h"
#include "rtmp.h"
extern "C" {
#include <libavformat/avformat.h>
}

/// Segundos de ventaja para conectar antes de que toque salir.
static constexpr uint64_t LEAD = 5;
/// Si la cola se atrasa más de dos segundos, se recupera desde un cuadro clave reciente.
static constexpr uint64_t LATE = SEC * 2;

static std::mutex queues_lock;
static std::map<std::pair<Encoder *, Encoder *>, std::weak_ptr<Queue>> queues;

static std::shared_ptr<Queue> queue_for(Encoder *v, Encoder *a)
{
	std::lock_guard<std::mutex> l(queues_lock);
	std::erase_if(queues, [](auto &x) { return x.second.expired(); });
	auto &w = queues[{v, a}];
	auto q = w.lock();
	if (!q)
		w = q = std::make_shared<Queue>(temp_folder);
	return q;
}

/// Convierte los paquetes en etiquetas FLV y las pasa al envío.
class Flv {
public:
	Flv(Rtmp &net, const Output &o) : net(net)
	{
		avformat_alloc_output_context2(&f, nullptr, "flv", nullptr);
		auto *buffer = static_cast<uint8_t *>(av_malloc(65536));
		f->pb = avio_alloc_context(buffer, 65536, 1, this, nullptr, [](void *p, const uint8_t *b, int n) { static_cast<Flv *>(p)->bytes.insert(static_cast<Flv *>(p)->bytes.end(), b, b + n); return n; }, nullptr);
		f->flags |= AVFMT_FLAG_CUSTOM_IO | AVFMT_FLAG_FLUSH_PACKETS;
		for (const Encoder *e : {o.video.get(), o.audio[0].get()}) {
			AVStream *t = avformat_new_stream(f, nullptr);
			avcodec_parameters_from_context(t->codecpar, e->ctx);
			t->codecpar->codec_tag = 0;
			t->avg_frame_rate = e->ctx->framerate;
		}
		AVDictionary *d = nullptr;
		av_dict_set(&d, "flvflags", "no_duration_filesize", 0);
		ok = avformat_write_header(f, &d) >= 0;
		av_dict_free(&d);
		started = ok;
		packet = av_packet_alloc();
		ok = ok && pass();
	}
	~Flv()
	{
		if (started)
			av_write_trailer(f);
		av_packet_free(&packet);
		av_freep(&f->pb->buffer);
		avio_context_free(&f->pb);
		avformat_free_context(f);
	}
	bool write(const Packet &p, const Data &d, int64_t base)
	{
		if (av_new_packet(packet, int(p.size)) < 0)
			return false;
		memcpy(packet->data, d->data() + p.at, p.size);
		packet->stream_index = p.video ? 0 : 1;
		packet->flags = p.key || !p.video ? AV_PKT_FLAG_KEY : 0;
		AVRational us = {1, 1000000}, tb = f->streams[packet->stream_index]->time_base;
		packet->dts = av_rescale_q(p.dts - base, us, tb);
		packet->pts = std::max(packet->dts, av_rescale_q(p.pts - base, us, tb));
		int r = av_write_frame(f, packet);
		av_packet_unref(packet);
		return r >= 0 && pass();
	}
	bool ok = false;

private:
	bool pass()
	{
		avio_flush(f->pb);
		size_t i = 0;
		if (!header && bytes.size() >= 13)
			header = true, i = 13; // cabecera del archivo: no se transmite
		while (bytes.size() - i >= 15) {
			const uint8_t *t = bytes.data() + i;
			size_t n = size_t(t[1]) << 16 | t[2] << 8 | t[3];
			if (bytes.size() - i < n + 15)
				break;
			uint32_t ms = uint32_t(t[7]) << 24 | t[4] << 16 | t[5] << 8 | t[6];
			if (t[0] == 18) {
				static const char SET[] = "\x02\x00\x0d@setDataFrame";
				std::vector<uint8_t> m;
				m.reserve(16 + n);
				m.insert(m.end(), SET, SET + 16);
				m.insert(m.end(), t + 11, t + 11 + n);
				if (!net.send(18, ms, m.data(), m.size()))
					return false;
			} else if (!net.send(t[0], ms, t + 11, n))
				return false;
			i += n + 15;
		}
		bytes.erase(bytes.begin(), bytes.begin() + i);
		return true;
	}
	Rtmp &net;
	AVFormatContext *f = nullptr;
	AVPacket *packet = nullptr;
	std::vector<uint8_t> bytes;
	bool header = false, started = false;
};

/// Un directo con su propio hilo. Espera el retraso, envía y vuelve a conectar si se corta.
class Sender : public Output {
public:
	Str url, key, fourcc;
	uint64_t delay = 0;
	int tries = 100, wait_s = 3;

	~Sender() override
	{
		cut_now = true;
		detach();
		if (thread.joinable())
			thread.join();
	}
	bool begin(Str &why) override
	{
		AVCodecID c = video->ctx->codec_id;
		fourcc = c == AV_CODEC_ID_HEVC ? "hvc1" : c == AV_CODEC_ID_AV1 ? "av01" : "";
		queue = queue_for(video.get(), audio[0].get());
		queue->join(reader);
		joined = now_ns();
		thread = std::thread([this] { run(); });
		return Output::begin(why);
	}
	void take(const Coded &p) override
	{
		if (ending || cut_now)
			return;
		if (stopping && uint64_t(p.dts) * 1000 >= stopping)
			return end_queue();
		queue->add(reader, p.data->data, size_t(p.data->size), p.pts, p.dts, p.video, p.video && p.key, p.came);
	}
	void broken(const Str &why) override
	{
		{
			std::lock_guard<std::mutex> l(why_lock);
			failed = why;
		}
		stopping = now_ns();
	}
	void stop(bool now) override
	{
		uint64_t none = 0;
		if (stopping.compare_exchange_strong(none, now_ns()))
			say("deteniendo");
		if (now)
			cut_now = true;
	}
	uint64_t bytes() override { return sent_bytes; }
	uint64_t frames() override { return frames_sent; }
	void stats(json &d) override
	{
		d["perdidos"] = dropped.load(), d["congestion"] = congestion.load(), d["conexion_ms"] = connect_ms.load();
		if (uint64_t s = delay / SEC) {
			d["retraso"] = s;
			// Segundos hasta que salga el primer cuadro, o hasta que termine de salir el último.
			if (uint64_t from = stopping ? stopping.load() : on_air ? 0 : joined.load())
				d["faltan"] = std::max<int64_t>(0, int64_t(s) - int64_t((now_ns() - from) / SEC));
		}
	}

private:
	std::shared_ptr<Queue> queue;
	Queue::Reader reader;
	std::thread thread;
	std::atomic<bool> cut_now{false}, on_air{false};
	// Cuándo se pidió parar, y cuándo llegó lo último: el codificador todavía guarda cuadros de antes.
	std::atomic<uint64_t> stopping{0}, ending{0}, sent_bytes{0}, joined{0}, frames_sent{0};
	std::atomic<int> dropped{0}, connect_ms{0};
	std::atomic<float> congestion{0};
	std::mutex why_lock;
	Str failed, detail;
	int64_t shift = INT64_MIN; // de dts a pts en los cuadros clave: así la imagen y el sonido quedan juntos

	void rest(uint64_t ns)
	{
		for (uint64_t end = now_ns() + ns; !cut_now && now_ns() < end;)
			hurry(), sleep_ms(uint32_t(std::min<uint64_t>(20, (end - now_ns()) / 1000000 + 1)));
	}
	/// No llega nada más. Lo que está en la cola sale igual, a su hora.
	void end_queue()
	{
		uint64_t none = 0;
		if (ending.compare_exchange_strong(none, now_ns()))
			queue->resign(reader);
	}
	/// Si el codificador se quedó mudo, no se le espera más.
	void hurry()
	{
		if (stopping && !ending && now_ns() > stopping + 5 * SEC)
			end_queue();
	}
	bool drained()
	{
		Packet p;
		return ending && (!queue->peek(reader, p) || p.came > ending);
	}
	static const char *why(Rtmp::Fault f)
	{
		switch (f) {
		case Rtmp::Fault::address: return "La dirección del servidor o la carpeta no es válida.";
		case Rtmp::Fault::rejected: return "El servidor rechazó la clave de transmisión.";
		case Rtmp::Fault::connect: return "No pude conectar con el servidor.";
		default: return "Se perdió la conexión.";
		}
	}
	void run()
	{
		name_thread("nora-envio");
		Str end = deliver();
		detach(); // si falló, el codificador deja de trabajar para este destino
		end_queue();
		queue->leave(reader);
		std::lock_guard<std::mutex> l(why_lock);
		finish(end.empty() ? failed : end, end.empty() ? "" : detail);
	}
	Str deliver()
	{
		bool aired = false;
		// Con retraso, un servidor caído se avisa ahora y no al final de la espera. La clave no se prueba:
		// publicar y cortar podría avisar a los seguidores o cerrar el directo en algunas plataformas.
		if (delay >= 2 * LEAD * SEC) {
			Rtmp net(cut_now);
			if (!net.open(url, key, fourcc, false) && !cut_now)
				return report(net);
			net.close();
			for (uint64_t at = joined + delay - LEAD * SEC, now; (now = now_ns()) < at && !cut_now;)
				rest(std::min<uint64_t>(at - now, SEC / 5));
		}
		bool steady = false;
		for (int left = tries, brief = 0; !cut_now;) {
			Rtmp net(cut_now);
			uint64_t t = now_ns();
			bool sent = false, open = false;
			if (net.open(url, key, fourcc)) {
				connect_ms = int((now_ns() - t) / 1000000);
				open = true, t = now_ns();
				sent = stream(net, aired);
			}
			sent_bytes += net.bytes;
			congestion = 0;
			if (cut_now || (net.fault == Rtmp::Fault::none && drained()))
				return "";
			// Varias plataformas aceptan una clave mala y cuelgan enseguida. Insistir no sirve.
			if (sent && now_ns() - t > 10 * SEC)
				steady = true, left = tries;
			else if (open && !steady && (++brief == 3 || !sent))
				net.fault = Rtmp::Fault::rejected;
			if (net.fault == Rtmp::Fault::none)
				net.fault = Rtmp::Fault::lost;
			if ((!aired && !delay) || net.fault == Rtmp::Fault::rejected)
				return report(net);
			if (!left--)
				return report(net);
			note(Level::info, "[nora-envio] se cortó: %s", net.error.c_str());
			say("reconectando");
			for (int i = 0; i < wait_s * 10 && !cut_now; i++) {
				rest(SEC / 10);
				forget();
				if (drained())
					return "";
			}
		}
		return "";
	}
	Str report(const Rtmp &net)
	{
		detail = net.error;
		return why(net.fault);
	}
	/// Lo que ya venció no se envía tarde ni antes de tiempo: se pierde, y el retraso queda igual.
	void forget()
	{
		Packet p;
		uint64_t now = now_ns();
		if (queue->peek(reader, p) && p.came + delay + LATE < now) {
			// Lo que se juntó mientras conectaba por primera vez no lo esperaba nadie: no cuenta como perdido.
			int gone = int(queue->seek(reader, now - delay));
			if (on_air)
				dropped += gone;
		}
	}
	bool stream(Rtmp &net, bool &aired)
	{
		std::unique_ptr<Flv> flv;
		Data data;
		std::shared_ptr<Block> from;
		int64_t base = 0;
		bool skipping = false, sent = false;
		// Con más retraso, lo que se cambie ahora saldría cuando el internet ya es otro.
		const bool adapts = delay < 10 * SEC;
		// Al conectar siempre hay algo esperando. Hasta ponerse al día no dice nada del internet, salvo que tarde demasiado.
		const uint64_t begun = now_ns();
		bool even = false;
		forget();
		while (!cut_now) {
			Packet p;
			if (!queue->peek(reader, p)) {
				if (ending)
					break;
				even = true;
				if (adapts)
					video->sending(this, 0);
				queue->wait(reader, 100);
				hurry();
				if (!net.keep())
					break;
				continue;
			}
			if (ending && p.came > ending)
				break;
			uint64_t now = now_ns(), due = p.came + delay;
			if (now < due) {
				rest(std::min<uint64_t>(due - now, SEC / 10));
				if (!net.keep())
					break;
				continue;
			}
			// Se empieza siempre en un cuadro clave.
			if (!flv && !p.key) {
				queue->advance(reader);
				continue;
			}
			uint64_t late = now - due;
			congestion = float(std::min(1.0, double(late) / LATE));
			even = even || late < SEC / 4 || now - begun > 8 * SEC;
			if (adapts && even)
				video->sending(this, due);
			// Evita que una congestión deje la emisión varios segundos detrás.
			// Se descartan paquetes antiguos de audio/vídeo hasta el siguiente cuadro clave reciente.
			if (late > LATE && sent) {
				dropped += queue->seek(reader, now - delay);
				skipping = false;
				continue;
			}
			if (p.video && sent) {
				if (late > LATE && !p.key)
					skipping = true;
				else if (p.key)
					skipping = false;
				if (skipping) {
					dropped++;
					queue->advance(reader);
					continue;
				}
			}
			if (p.block != from) {
				data = p.block->get();
				from = p.block;
			}
			if (p.key && p.video && shift == INT64_MIN)
				shift = p.pts - p.dts;
			if (p.video)
				p.pts -= shift, p.dts -= shift;
			if (!flv) {
				base = p.dts;
				flv = std::make_unique<Flv>(net, *this);
				if (!flv->ok)
					break;
			}
			if (data && p.dts >= base && !flv->write(p, data, base))
				break;
			if (!sent) {
				sent = aired = true;
				on_air = true, say(stopping ? "deteniendo" : "activa");
			}
			sent_bytes += net.bytes, net.bytes = 0;
			frames_sent += p.video;
			queue->advance(reader);
		}
		video->sending(this, Encoder::GONE);
		return sent;
	}
};

std::shared_ptr<Output> make_sender(const Str &url, const Str &key, uint32_t delay, int tries, int pause)
{
	auto s = std::make_shared<Sender>();
	s->url = url, s->key = key, s->delay = delay * SEC, s->tries = tries, s->wait_s = pause;
	return s;
}
void sender_stats(json &out)
{
	size_t ram = 0, disk = 0;
	std::lock_guard<std::mutex> l(queues_lock);
	for (auto &[_, w] : queues)
		if (auto q = w.lock())
			ram += q->in_ram(), disk += q->on_disk();
	out["cola_ram"] = double(ram) / 1048576;
	out["cola_disco"] = double(disk) / 1048576;
}
