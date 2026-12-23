// Archivos de video y sonido, listas, y direcciones de internet (SRT, RTMP, RTSP, HLS…).
#include "remuestreo.h"
#include "sonido.h"
#include "video_de.h"
#include <algorithm>
extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
}
namespace {
class Media : public Source {
	std::thread thread;
	std::atomic<bool> quit{false}, visible{false}, again{false};
	std::mutex lock;
	std::condition_variable room;
	std::deque<std::pair<uint64_t, Frame>> frames; // hora en que toca mostrarlo
	bool over = false;
	Loader loader;
	Frame showing;
	Shot shot;
	json now_settings;

	void update() override
	{
		stop();
		now_settings = settings;
		if (visible || !flag(settings, "close_when_inactive"))
			start();
	}
	void start()
	{
		quit = false, again = false;
		loader.linear_alpha = flag(now_settings, "linear_alpha");
		{
			std::lock_guard<std::mutex> l(lock);
			frames.clear(), over = false;
		}
		thread = std::thread([this, s = now_settings] { run(s); });
	}
	void stop()
	{
		quit = true;
		room.notify_all();
		if (thread.joinable())
			thread.join();
		std::lock_guard<std::mutex> l(lock);
		frames.clear();
	}
	void shown(bool on) override
	{
		bool was = visible.exchange(on);
		if (on && !was) {
			if (!thread.joinable() || flag(settings, "close_when_inactive"))
				stop(), start();
			else if (flag(settings, "is_local_file", true) && flag(settings, "restart_on_activate", true))
				again = true, room.notify_all();
		} else if (!on && was && flag(settings, "close_when_inactive"))
			stop();
	}
	Shot shoot(uint64_t now) override
	{
		Frame f;
		{
			std::lock_guard<std::mutex> l(lock);
			while (!frames.empty() && frames.front().first <= now + SEC / 250)
				f = frames.front().second, frames.pop_front();
			if (over && frames.empty() && !f && flag(settings, "clear_on_media_end", true))
				shot = {}, showing = nullptr;
		}
		room.notify_all();
		if (f) {
			showing = f;
			shot = loader.load(f, "", std::to_string(whole(settings, "color_range")));
			w = f->width, h = f->height, shot.mark = new_mark();
		}
		return shot;
	}
	void run(const json s)
	{
		name_thread("nora-video");
		bool local = flag(s, "is_local_file", true), told = false;
		while (!quit) {
			again = false;
			bool ok = once(s, local);
			if (quit)
				return;
			if (again)
				continue;
			if (ok && local && flag(s, "looping"))
				continue;
			if (!ok && !told) {
				told = true;
				event("aviso", {{"fuente", id}, {"texto", (local ? "No pude abrir el archivo de «" : "No pude conectar «") + name + (local ? "»." : "». Sigo intentando.")}});
			}
			if (!local) {
				// Un directo que se corta se vuelve a buscar.
				for (int i = 0, n = std::max(1, whole(s, "reconnect_delay_sec", 10)) * 10; i < n && !quit && !again; i++)
					sleep_ms(100);
				continue;
			}
			std::unique_lock<std::mutex> l(lock);
			over = true;
			room.wait(l, [&] { return quit || again; });
			over = false;
		}
	}
	struct Track {
		AVCodecContext *x = nullptr;
		int index = -1;
		AVRational base{};
		~Track() { avcodec_free_context(&x); }
	};
	static bool open(AVFormatContext *f, AVMediaType type, Track &t, bool card)
	{
		const AVCodec *c = nullptr;
		t.index = av_find_best_stream(f, type, -1, -1, &c, 0);
		if (t.index < 0 || !c)
			return false;
		AVStream *st = f->streams[t.index];
		// El decodificador propio de VP8 y VP9 en FFmpeg no trae la transparencia; el de libvpx sí.
		if (AVDictionaryEntry *a = av_dict_get(st->metadata, "alpha_mode", nullptr, AV_DICT_IGNORE_SUFFIX); a && atoi(a->value) == 1)
			if (const AVCodec *v = avcodec_find_decoder_by_name(st->codecpar->codec_id == AV_CODEC_ID_VP8 ? "libvpx" : "libvpx-vp9"))
				c = v, card = false;
		t.base = st->time_base;
		t.x = avcodec_alloc_context3(c);
		avcodec_parameters_to_context(t.x, st->codecpar);
		t.x->pkt_timebase = t.base;
		t.x->thread_count = 0;
		if (card)
			for (int i = 0; const AVCodecHWConfig *h = avcodec_get_hw_config(c, i); i++) {
#ifdef _WIN32
				if (h->device_type != AV_HWDEVICE_TYPE_D3D11VA)
					continue;
#endif
				if ((h->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && av_hwdevice_ctx_create(&t.x->hw_device_ctx, h->device_type, nullptr, nullptr, 0) >= 0)
					break;
			}
		return avcodec_open2(t.x, c, nullptr) >= 0;
	}
	/// Reproduce una vez. Falso si no se pudo abrir.
	bool once(const json &s, bool local)
	{
		Str url = text(s, local ? "local_file" : "input"), format = text(s, "input_format");
		if (url.empty())
			return true;
		AVFormatContext *f = avformat_alloc_context();
		f->interrupt_callback = {[](void *p) { return int(static_cast<Media *>(p)->quit || static_cast<Media *>(p)->again); }, this};
		AVDictionary *o = nullptr;
		av_dict_parse_string(&o, text(s, "ffmpeg_options").c_str(), "=", " ", 0);
		if (!local) {
			av_dict_set(&o, "rw_timeout", "15000000", AV_DICT_DONT_OVERWRITE);
			av_dict_set_int(&o, "buffer_size", int64_t(whole(s, "buffering_mb", 2)) * 1000000, AV_DICT_DONT_OVERWRITE);
		}
		const AVInputFormat *in = format.empty() ? nullptr : av_find_input_format(format.c_str());
		int r = avformat_open_input(&f, url.c_str(), in, &o);
		av_dict_free(&o);
		if (r < 0)
			return false;
		avformat_find_stream_info(f, nullptr);
		Track v, a;
		bool video = open(f, AVMEDIA_TYPE_VIDEO, v, flag(s, "hw_decode")), audio = open(f, AVMEDIA_TYPE_AUDIO, a, false);
		if (!video && !audio) {
			avformat_close_input(&f);
			return false;
		}
		double speed = local ? std::clamp(num(s, "speed_percent", 100), 1.0, 200.0) / 100 : 1;
		SwrContext *swr = nullptr;
		AVPacket *p = av_packet_alloc();
		Frame d = new_frame();
		uint64_t start = 0, last = 0;
		int64_t zero = AV_NOPTS_VALUE;
		double rate = v.index >= 0 ? av_q2d(av_guess_frame_rate(f, f->streams[v.index], nullptr)) : 0;
		Loader convert;
		auto when = [&](int64_t pts, AVRational base) {
			int64_t us = av_rescale_q(pts, base, AVRational{1, 1000000});
			// En un archivo, el inicio lo dice el archivo; en un directo, lo primero que llega.
			if (zero == AV_NOPTS_VALUE)
				zero = local && f->start_time != AV_NOPTS_VALUE ? f->start_time : us, start = now_ns() + SEC / (local ? 20 : 5);
			return start + uint64_t(std::max<int64_t>(0, int64_t(double(us - zero) * 1000 / speed)));
		};
		std::vector<float> out;
		auto stale = [&] { return !frames.empty() && frames.front().first + SEC / 4 < now_ns(); };
		auto drain = [&](Track &t, bool image) {
			while (!quit && !again && avcodec_receive_frame(t.x, d.get()) >= 0) {
				int64_t pts = d->best_effort_timestamp;
				uint64_t at = pts == AV_NOPTS_VALUE ? last + uint64_t(1e9 / std::max(1.0, rate)) : when(pts, t.base);
				if (!local && (at + SEC * 2 < now_ns() || at > now_ns() + SEC * 5))
					zero = AV_NOPTS_VALUE, at = when(pts, t.base); // el directo saltó: se vuelve a poner en hora
				if (image) {
					last = at;
					Frame copy = new_frame();
					av_frame_ref(copy.get(), d.get());
					if (Frame ready = convert.ready(copy)) {
						std::unique_lock<std::mutex> l(lock);
						// Pocos cuadros por delante: cada uno en 1080p son 3 MB.
						while (!quit && !again && frames.size() >= 8 && !stale())
							room.wait_for(l, std::chrono::milliseconds(20));
						// Suena aunque nadie mire la imagen: lo que ya pasó se tira.
						while (frames.size() >= 8)
							frames.pop_front();
						frames.push_back({at, ready});
					}
				} else {
					if (!swr) {
						swr = to_stereo(d->ch_layout, AVSampleFormat(d->format), d->sample_rate, int(RATE / speed));
						if (!swr)
							return;
					}
					out.resize(size_t(swr_get_out_samples(swr, d->nb_samples)) * 2);
					uint8_t *o2[] = {reinterpret_cast<uint8_t *>(out.data())};
					int n = swr_convert(swr, o2, int(out.size() / 2), const_cast<const uint8_t **>(d->extended_data), d->nb_samples);
					// No se adelanta más de medio segundo: el mezclador guarda dos.
					while (!quit && !again && at > now_ns() + SEC / 2)
						sleep_ms(10);
					if (n > 0 && line && (visible || !flag(settings, "restart_on_activate", true) || !video))
						line->write(out.data(), n, at);
				}
				av_frame_unref(d.get());
			}
		};
		while (!quit && !again && av_read_frame(f, p) >= 0) {
			if (video && p->stream_index == v.index && avcodec_send_packet(v.x, p) >= 0)
				drain(v, true);
			else if (audio && p->stream_index == a.index && avcodec_send_packet(a.x, p) >= 0)
				drain(a, false);
			av_packet_unref(p);
		}
		if (!quit && !again) {
			if (video)
				avcodec_send_packet(v.x, nullptr), drain(v, true);
			if (audio)
				avcodec_send_packet(a.x, nullptr), drain(a, false);
			// El último cuadro se ve lo que le toca.
			uint64_t end = std::max(last + uint64_t(rate > 0 ? 1e9 / rate : 0), start);
			if (f->duration > 0 && local && zero != AV_NOPTS_VALUE)
				end = std::max(end, std::min(end + SEC, start + uint64_t(double(f->duration) * 1000 / speed)));
			while (!quit && !again && now_ns() < end)
				sleep_ms(5);
		}
		if (again) {
			std::lock_guard<std::mutex> l(lock);
			frames.clear();
		}
		av_packet_free(&p);
		swr_free(&swr);
		avformat_close_input(&f);
		return true;
	}
	void press(const Str &) override { again = true, room.notify_all(); }

public:
	~Media() override { stop(); }
};
Register media({"ffmpeg_source", "ffmpeg_source", "Multimedia", true, true, false,
	{{"is_local_file", true}, {"looping", false}, {"clear_on_media_end", true}, {"restart_on_activate", true}, {"linear_alpha", false}, {"reconnect_delay_sec", 10}, {"buffering_mb", 2}, {"speed_percent", 100}},
	[](const json &s, Source *) {
		json f = json::array({form::toggle("is_local_file", "Archivo local")});
		if (flag(s, "is_local_file", true)) {
			for (json x : {form::path("local_file", "Archivo local",
							   "Todos los archivos multimedia (*.mp4 *.m4v *.ts *.mov *.mxf *.flv *.mkv *.avi *.mp3 *.ogg *.aac *.wav *.gif *.webm);;Archivos de vídeo (*.mp4 *.m4v *.ts *.mov *.mxf *.flv *.mkv *.avi *.gif *.webm);;Archivos de audio (*.mp3 *.aac *.ogg *.wav);;Todos los archivos (*.*)"),
					 form::toggle("looping", "Bucle"), form::toggle("restart_on_activate", "Reiniciar la reproducción cuando la fuente esté activa")})
				f.push_back(x);
		} else {
			for (json x : {form::whole("buffering_mb", "Memoria intermedia", 0, 16, 1, " MB", true), form::words("input", "Entrada"), form::words("input_format", "Formato de entrada"), form::whole("reconnect_delay_sec", "Espera para reconectar", 1, 60, 1, " s", true)})
				f.push_back(x);
		}
		f.push_back(form::toggle("hw_decode", "Utilizar la decodificación por hardware cuando esté disponible"));
		f.push_back(form::toggle("clear_on_media_end", "No mostrar nada al terminar la reproducción"));
		f.push_back(form::toggle("close_when_inactive", "Cerrar archivo cuando esté inactivo"));
		if (flag(s, "is_local_file", true))
			f.push_back(form::whole("speed_percent", "Velocidad", 1, 200, 1, "%", true));
		f.push_back(form::choice("color_range", "Gama de Color YUV", json::array({form::option("Automático", 0), form::option("Limitado", 1), form::option("Completo", 2)}), "entero"));
		f.push_back(form::toggle("linear_alpha", "Aplicar alfa en espacio lineal"));
		f.push_back(form::words("ffmpeg_options", "Opciones FFmpeg"));
		return f;
	},
	maker<Media>()});
}
