#include "envio.h"
#include "cola.h"
#include "rtmp.h"
#include <thread>
extern "C" {
#include <libavformat/avformat.h>
}

static constexpr uint64_t SEC = 1000000000;
/// Segundos de ventaja para conectar antes de que toque salir.
static constexpr uint64_t LEAD = 5;
/// Con más atraso que esto se saltan cuadros hasta el próximo clave; con mucho más, también el sonido.
static constexpr uint64_t LATE = SEC * 3 / 2, LOST = SEC * 8;

static Str folder;
static std::mutex queues_lock;
static std::map<std::pair<obs_encoder_t *, obs_encoder_t *>, std::weak_ptr<Queue>> queues;

static std::shared_ptr<Queue> queue_for(obs_encoder_t *v, obs_encoder_t *a)
{
	std::lock_guard<std::mutex> l(queues_lock);
	std::erase_if(queues, [](auto &x) { return x.second.expired(); });
	auto &w = queues[{v, a}];
	auto q = w.lock();
	if (!q)
		w = q = std::make_shared<Queue>(folder);
	return q;
}

/// Convierte los paquetes en etiquetas FLV y las pasa al envío.
class Flv {
public:
	Flv(Rtmp &net, obs_output_t *o) : net(net)
	{
		avformat_alloc_output_context2(&f, nullptr, "flv", nullptr);
		auto *buffer = static_cast<uint8_t *>(av_malloc(65536));
		f->pb = avio_alloc_context(buffer, 65536, 1, this, nullptr, [](void *p, const uint8_t *b, int n) { static_cast<Flv *>(p)->bytes.insert(static_cast<Flv *>(p)->bytes.end(), b, b + n); return n; }, nullptr);
		f->flags |= AVFMT_FLAG_CUSTOM_IO | AVFMT_FLAG_FLUSH_PACKETS;
		obs_encoder_t *v = obs_output_get_video_encoder(o), *a = obs_output_get_audio_encoder(o, 0);
		AVCodecParameters *p = avformat_new_stream(f, nullptr)->codecpar;
		Str codec = obs_encoder_get_codec(v);
		p->codec_type = AVMEDIA_TYPE_VIDEO;
		p->codec_id = codec == "hevc" ? AV_CODEC_ID_HEVC : codec == "av1" ? AV_CODEC_ID_AV1 : AV_CODEC_ID_H264;
		p->width = int(obs_encoder_get_width(v)), p->height = int(obs_encoder_get_height(v));
		OBSDataAutoRelease vs = obs_encoder_get_settings(v), as = obs_encoder_get_settings(a);
		p->bit_rate = obs_data_get_int(vs, "bitrate") * 1000;
		if (const video_output_info *i = video_output_get_info(obs_encoder_video(v)))
			f->streams[0]->avg_frame_rate = {int(i->fps_num), int(i->fps_den * std::max(1u, obs_encoder_get_frame_rate_divisor(v)))};
		extra(p, v);
		p = avformat_new_stream(f, nullptr)->codecpar;
		p->codec_type = AVMEDIA_TYPE_AUDIO;
		p->codec_id = AV_CODEC_ID_AAC;
		p->sample_rate = int(obs_encoder_get_sample_rate(a));
		p->bit_rate = obs_data_get_int(as, "bitrate") * 1000;
		av_channel_layout_default(&p->ch_layout, int(audio_output_get_channels(obs_get_audio())));
		extra(p, a);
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
	static void extra(AVCodecParameters *p, obs_encoder_t *e)
	{
		uint8_t *d = nullptr;
		size_t n = 0;
		if (!obs_encoder_get_extra_data(e, &d, &n) || !n)
			return;
		p->extradata = static_cast<uint8_t *>(av_mallocz(n + AV_INPUT_BUFFER_PADDING_SIZE));
		memcpy(p->extradata, d, n);
		p->extradata_size = int(n);
	}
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

struct Sender {
	obs_output_t *output;
	Str url, key, fourcc;
	uint64_t delay = 0, joined = 0;
	int tries = 100, pause = 3;
	std::shared_ptr<Queue> queue;
	Queue::Reader reader;
	std::thread thread;
	std::atomic<bool> cut{false};
	// Cuándo se pidió parar, y cuándo llegó lo último: el codificador todavía guarda cuadros de antes.
	std::atomic<uint64_t> stopping{0}, ending{0}, bytes{0};
	std::atomic<int> dropped{0}, connect_ms{0}, code{OBS_OUTPUT_SUCCESS};
	std::atomic<float> congestion{0};
	int64_t shift = INT64_MIN; // de dts a pts en los cuadros clave: así la imagen y el sonido quedan juntos

	void say(Sending what, int code = 0)
	{
		calldata_t c = {};
		calldata_set_int(&c, "estado", int(what));
		calldata_set_int(&c, "code", code);
		signal_handler_signal(obs_output_get_signal_handler(output), "nora_envio", &c);
		calldata_free(&c);
	}
	void rest(uint64_t ns)
	{
		for (uint64_t end = os_gettime_ns() + ns; !cut && os_gettime_ns() < end;)
			hurry(), os_sleep_ms(uint32_t(std::min<uint64_t>(20, (end - os_gettime_ns()) / 1000000 + 1)));
	}
	/// No llega nada más. Lo que está en la cola sale igual, a su hora.
	void finish()
	{
		uint64_t none = 0;
		if (!ending.compare_exchange_strong(none, os_gettime_ns()))
			return;
		queue->resign(reader);
		obs_output_end_data_capture(output);
	}
	/// Si el codificador se quedó mudo, no se le espera más.
	void hurry()
	{
		if (stopping && !ending && os_gettime_ns() > stopping + 5 * SEC)
			finish();
	}
	bool drained()
	{
		Packet p;
		return ending && (!queue->peek(reader, p) || p.came > ending);
	}
	static int why(Rtmp::Fault f)
	{
		return f == Rtmp::Fault::address ? OBS_OUTPUT_BAD_PATH : f == Rtmp::Fault::rejected ? OBS_OUTPUT_INVALID_STREAM : f == Rtmp::Fault::connect ? OBS_OUTPUT_CONNECT_FAILED : OBS_OUTPUT_DISCONNECTED;
	}
	void run()
	{
		int end = deliver();
		finish(); // si falló, el codificador deja de trabajar para este destino
		queue->leave(reader);
		say(Sending::ended, end ? end : code.load());
	}
	int deliver()
	{
		bool aired = false;
		// Con retraso, un servidor caído se avisa ahora y no al final de la espera. La clave no se prueba:
		// publicar y cortar podría avisar a los seguidores o cerrar el directo en algunas plataformas.
		if (delay >= 2 * LEAD * SEC) {
			Rtmp net(cut);
			if (!net.open(url, key, fourcc, false) && !cut)
				return report(net);
			net.close();
			for (uint64_t at = joined + delay - LEAD * SEC, now; (now = os_gettime_ns()) < at && !cut;)
				rest(std::min<uint64_t>(at - now, SEC / 5));
		}
		bool steady = false;
		for (int left = tries, brief = 0; !cut;) {
			Rtmp net(cut);
			uint64_t t = os_gettime_ns();
			bool sent = false, open = false;
			if (net.open(url, key, fourcc)) {
				connect_ms = int((os_gettime_ns() - t) / 1000000);
				open = true, t = os_gettime_ns();
				sent = stream(net, aired);
			}
			bytes += net.bytes;
			congestion = 0;
			if (cut || (net.fault == Rtmp::Fault::none && drained()))
				return 0;
			// Varias plataformas aceptan una clave mala y cuelgan enseguida. Insistir no sirve.
			if (sent && os_gettime_ns() - t > 10 * SEC)
				steady = true, left = tries;
			else if (open && !steady && (++brief == 3 || !sent))
				net.fault = Rtmp::Fault::rejected;
			if (net.fault == Rtmp::Fault::none)
				net.fault = Rtmp::Fault::lost;
			if ((!aired && !delay) || net.fault == Rtmp::Fault::rejected)
				return report(net);
			if (!left--)
				return report(net);
			blog(LOG_INFO, "[nora-envio] se cortó: %s", net.error.c_str());
			say(Sending::lost);
			for (int i = 0; i < pause * 10 && !cut; i++) {
				rest(SEC / 10);
				forget();
				if (drained())
					return 0;
			}
		}
		return 0;
	}
	int report(const Rtmp &net)
	{
		if (!net.error.empty())
			obs_output_set_last_error(output, net.error.c_str());
		return why(net.fault);
	}
	/// Lo que ya venció no se envía tarde ni antes de tiempo: se pierde, y el retraso queda igual.
	void forget()
	{
		Packet p;
		uint64_t now = os_gettime_ns();
		if (queue->peek(reader, p) && p.came + delay + LATE < now)
			dropped += queue->seek(reader, now - delay);
	}
	bool stream(Rtmp &net, bool &aired)
	{
		std::unique_ptr<Flv> flv;
		Data data;
		std::shared_ptr<Block> from;
		int64_t base = 0;
		bool skipping = false, sent = false;
		forget();
		while (!cut) {
			Packet p;
			if (!queue->peek(reader, p)) {
				if (ending)
					break;
				queue->wait(reader, 100);
				hurry();
				if (!net.keep())
					break;
				continue;
			}
			if (ending && p.came > ending)
				break;
			uint64_t now = os_gettime_ns(), due = p.came + delay;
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
			if (late > LOST && sent) {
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
				flv = std::make_unique<Flv>(net, output);
				if (!flv->ok)
					break;
			}
			if (data && p.dts >= base && !flv->write(p, data, base))
				break;
			if (!sent) {
				sent = aired = true;
				say(Sending::live);
			}
			bytes += net.bytes, net.bytes = 0;
			queue->advance(reader);
		}
		return sent;
	}
};

static void packet(void *p, encoder_packet *k)
{
	auto *s = static_cast<Sender *>(p);
	if (!k || s->ending || s->cut)
		return;
	int64_t dts = k->sys_dts_usec, ahead = (k->pts - k->dts) * 1000000 * k->timebase_num / k->timebase_den;
	bool video = k->type == OBS_ENCODER_VIDEO;
	if (s->stopping && uint64_t(dts) * 1000 >= s->stopping)
		return s->finish();
	s->queue->add(s->reader, k->data, k->size, dts + ahead, dts, video, video && k->keyframe, os_gettime_ns());
}

bool sender_available() { return Rtmp::available(); }
void register_sender(const Str &where)
{
	folder = where;
	static obs_output_info i = {};
	i.id = "nora_envio";
	i.flags = OBS_OUTPUT_AV | OBS_OUTPUT_ENCODED;
	i.encoded_video_codecs = "h264;hevc;av1";
	i.encoded_audio_codecs = "aac";
	i.get_name = [](void *) { return "Envío propio"; };
	i.create = [](obs_data_t *d, obs_output_t *o) -> void * {
		auto *s = new Sender;
		s->output = o;
		s->url = text(d, "url"), s->key = text(d, "clave");
		s->delay = uint64_t(num(d, "retraso")) * SEC;
		s->tries = int(num(d, "reintentos", 100)), s->pause = std::max(1, int(num(d, "espera", 3)));
		proc_handler_add(obs_output_get_proc_handler(o), "void cortar()", [](void *p, calldata_t *) { static_cast<Sender *>(p)->cut = true; }, s);
		// Si falla el codificador, libobs para la salida y aquí llega el motivo.
		signal_handler_connect(obs_output_get_signal_handler(o), "stop", [](void *p, calldata_t *c) {
			if (int code = int(calldata_int(c, "code")))
				static_cast<Sender *>(p)->code = code;
		}, s);
		signal_handler_add(obs_output_get_signal_handler(o), "void nora_envio(int estado, int code)");
		return s;
	};
	i.destroy = [](void *p) {
		auto *s = static_cast<Sender *>(p);
		s->cut = true;
		if (s->thread.joinable())
			s->thread.join();
		delete s;
	};
	i.start = [](void *p) {
		auto *s = static_cast<Sender *>(p);
		if (s->thread.joinable() || !obs_output_can_begin_data_capture(s->output, 0) || !obs_output_initialize_encoders(s->output, 0))
			return false;
		obs_encoder_t *v = obs_output_get_video_encoder(s->output);
		Str codec = obs_encoder_get_codec(v);
		s->fourcc = codec == "hevc" ? "hvc1" : codec == "av1" ? "av01" : "";
		s->queue = queue_for(v, obs_output_get_audio_encoder(s->output, 0));
		s->queue->join(s->reader);
		s->joined = os_gettime_ns();
		if (!obs_output_begin_data_capture(s->output, 0)) {
			s->queue->leave(s->reader);
			return false;
		}
		s->thread = std::thread([s] { s->run(); });
		return true;
	};
	i.stop = [](void *p, uint64_t at) {
		auto *s = static_cast<Sender *>(p);
		s->stopping = at ? at : os_gettime_ns();
		if (!at || s->cut)
			s->finish();
	};
	i.encoded_packet = packet;
	i.get_total_bytes = [](void *p) { return static_cast<Sender *>(p)->bytes.load(); };
	i.get_dropped_frames = [](void *p) { return static_cast<Sender *>(p)->dropped.load(); };
	i.get_congestion = [](void *p) { return static_cast<Sender *>(p)->congestion.load(); };
	i.get_connect_time_ms = [](void *p) { return static_cast<Sender *>(p)->connect_ms.load(); };
	obs_register_output(&i);
}
void sender_cut(obs_output_t *o)
{
	calldata_t c = {};
	proc_handler_call(obs_output_get_proc_handler(o), "cortar", &c);
	calldata_free(&c);
}
void sender_stats(obs_data_t *out)
{
	size_t ram = 0, disk = 0;
	std::lock_guard<std::mutex> l(queues_lock);
	for (auto &[_, w] : queues)
		if (auto q = w.lock())
			ram += q->in_ram(), disk += q->on_disk();
	obs_data_set_double(out, "cola_ram", ram / 1048576.0);
	obs_data_set_double(out, "cola_disco", disk / 1048576.0);
}
