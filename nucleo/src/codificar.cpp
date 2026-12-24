// Compresión de video y sonido con libavcodec: NVIDIA, AMD, Intel, VA-API o procesador.
#include "sonido.h"
#include "video.h"
#include <sstream>
#include <algorithm>
extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
}

static Str problem(int code)
{
	char s[AV_ERROR_MAX_STRING_SIZE] = "";
	av_strerror(code, s, sizeof s);
	return s;
}
// ---- Reparto
void Encoder::join(Taker *t, int track)
{
	std::lock_guard<std::mutex> l(takers_lock);
	takers.push_back({t, track});
	want_key = true;
}
void Encoder::leave(Taker *t)
{
	std::lock_guard<std::mutex> l(takers_lock);
	std::erase_if(takers, [&](auto &x) { return x.first == t; });
}
void Encoder::give(Coded &p)
{
	p.came = now_ns();
	std::lock_guard<std::mutex> l(takers_lock);
	for (auto &[t, track] : takers)
		p.track = track, t->take(p);
}
void Encoder::fail(const Str &why)
{
	std::lock_guard<std::mutex> l(takers_lock);
	for (auto &[t, _] : takers)
		t->broken(why);
}

// ---- Catálogo
struct Maker {
	const char *id, *name, *codec, *lib;
	enum { cpu, nvidia, amd, intel, vaapi } brand;
};
static const Maker VIDEO[] = {
	{"obs_nvenc_h264_tex", "NVIDIA NVENC H.264", "h264", "h264_nvenc", Maker::nvidia},
	{"obs_nvenc_hevc_tex", "NVIDIA NVENC HEVC", "hevc", "hevc_nvenc", Maker::nvidia},
	{"obs_nvenc_av1_tex", "NVIDIA NVENC AV1", "av1", "av1_nvenc", Maker::nvidia},
#ifdef _WIN32
	{"h264_texture_amf", "AMD H.264", "h264", "h264_amf", Maker::amd},
	{"h265_texture_amf", "AMD HEVC", "hevc", "hevc_amf", Maker::amd},
	{"av1_texture_amf", "AMD AV1", "av1", "av1_amf", Maker::amd},
	{"obs_qsv11_v2", "Intel QuickSync H.264", "h264", "h264_qsv", Maker::intel},
	{"obs_qsv11_hevc", "Intel QuickSync HEVC", "hevc", "hevc_qsv", Maker::intel},
	{"obs_qsv11_av1", "Intel QuickSync AV1", "av1", "av1_qsv", Maker::intel},
#else
	{"ffmpeg_vaapi_tex", "VA-API H.264", "h264", "h264_vaapi", Maker::vaapi},
	{"hevc_ffmpeg_vaapi_tex", "VA-API HEVC", "hevc", "hevc_vaapi", Maker::vaapi},
	{"av1_ffmpeg_vaapi_tex", "VA-API AV1", "av1", "av1_vaapi", Maker::vaapi},
#endif
	{"obs_x264", "x264", "h264", "libx264", Maker::cpu},
	{"ffmpeg_svt_av1", "SVT-AV1", "av1", "libsvtav1", Maker::cpu},
	{"ffmpeg_aom_av1", "AOM AV1", "av1", "libaom-av1", Maker::cpu},
	{"ffmpeg_openh264", "OpenH264", "h264", "libopenh264", Maker::cpu},
};
struct Voice {
	const char *id, *name, *codec, *lib;
	AVSampleFormat want;
};
static const Voice AUDIO[] = {
	{"ffmpeg_aac", "FFmpeg AAC", "aac", "aac", AV_SAMPLE_FMT_FLTP},
	{"ffmpeg_opus", "FFmpeg Opus", "opus", "libopus", AV_SAMPLE_FMT_FLT},
	{"ffmpeg_pcm_s16le", "PCM de 16 bits", "pcm_s16le", "pcm_s16le", AV_SAMPLE_FMT_S16},
	{"ffmpeg_pcm_s24le", "PCM de 24 bits", "pcm_s24le", "pcm_s24le", AV_SAMPLE_FMT_S32},
	{"ffmpeg_pcm_f32le", "PCM de 32 bits", "pcm_f32le", "pcm_f32le", AV_SAMPLE_FMT_FLT},
	{"ffmpeg_alac", "ALAC de 24 bits", "alac", "alac", AV_SAMPLE_FMT_S32P},
	{"ffmpeg_flac", "FLAC de 16 bits", "flac", "flac", AV_SAMPLE_FMT_S16},
};
static const Maker *maker_of(const Str &id)
{
	for (const Maker &m : VIDEO)
		if (id == m.id)
			return &m;
	return nullptr;
}

static AVBufferRef *vaapi_device()
{
	AVBufferRef *d = nullptr;
#ifndef _WIN32
	av_hwdevice_ctx_create(&d, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0);
#endif
	return d;
}
/// Se ve abriendo un codificador pequeño: que la biblioteca lo traiga no dice que la tarjeta lo tenga.
static bool works(const Maker &m)
{
	if (m.brand == Maker::intel) {
		Str why;
		bool ok = open_intel(m.codec, 640, 480, 30, 1, {{"bitrate", 1000}}, why) != nullptr;
		if (!ok)
			note(Level::info, "%s no está en este equipo: %s", m.name, why.c_str());
		return ok;
	}
#ifdef _WIN32
	if (m.brand == Maker::nvidia) {
		Str why;
		int r = nvidia_has(m.codec, why);
		if (!r)
			note(Level::info, "%s no está en este equipo: %s", m.name, why.c_str());
		if (r >= 0)
			return r;
	}
#endif
	const AVCodec *c = avcodec_find_encoder_by_name(m.lib);
	if (!c || m.brand == Maker::cpu)
		return c;
	AVCodecContext *x = avcodec_alloc_context3(c);
	x->width = 640, x->height = 360, x->time_base = {1, 30}, x->pix_fmt = AV_PIX_FMT_NV12, x->bit_rate = 1000000;
	AVBufferRef *d = nullptr;
	if (m.brand == Maker::vaapi) {
		if (!(d = vaapi_device())) {
			avcodec_free_context(&x);
			return false;
		}
		x->hw_frames_ctx = av_hwframe_ctx_alloc(d);
		auto *f = reinterpret_cast<AVHWFramesContext *>(x->hw_frames_ctx->data);
		f->format = AV_PIX_FMT_VAAPI, f->sw_format = AV_PIX_FMT_NV12, f->width = 640, f->height = 360, f->initial_pool_size = 2;
		av_hwframe_ctx_init(x->hw_frames_ctx);
		x->pix_fmt = AV_PIX_FMT_VAAPI;
	}
	int old = av_log_get_level();
	av_log_set_level(AV_LOG_QUIET);
	int r = avcodec_open2(x, c, nullptr);
	bool ok = r >= 0;
	av_log_set_level(old);
	if (!ok)
		note(Level::info, "%s no está en este equipo: %s", m.name, problem(r).c_str());
	avcodec_free_context(&x);
	av_buffer_unref(&d);
	return ok;
}
json encoder_kinds()
{
	static const json all = [] {
		json out = json::array();
		// Cada marca se prueba en su hilo: abrir la de otra tarjeta puede tardar.
		std::vector<std::thread> t;
		std::vector<char> ok(std::size(VIDEO));
		for (int brand : {Maker::cpu, Maker::nvidia, Maker::amd, Maker::intel, Maker::vaapi})
			t.emplace_back([&, brand] {
				for (size_t i = 0; i < std::size(VIDEO); i++)
					if (VIDEO[i].brand == brand)
						ok[i] = works(VIDEO[i]);
			});
		for (auto &x : t)
			x.join();
		for (size_t i = 0; i < std::size(VIDEO); i++)
			if (ok[i])
				out.push_back({{"tipo", VIDEO[i].id}, {"nombre", VIDEO[i].name}, {"codec", VIDEO[i].codec}, {"imagen", true}, {"grafica", VIDEO[i].brand != Maker::cpu}});
		for (const Voice &v : AUDIO)
			if (avcodec_find_encoder_by_name(v.lib))
				out.push_back({{"tipo", v.id}, {"nombre", v.name}, {"codec", v.codec}, {"imagen", false}, {"grafica", false}});
		return out;
	}();
	return all;
}

// ---- Video
static void options(const Maker &m, AVCodecContext *x, AVDictionary **d, const json &s, double fps)
{
	auto set = [&](const char *k, const Str &v) {
		if (!v.empty())
			av_dict_set(d, k, v.c_str(), 0);
	};
	Str rc = text(s, "rate_control", "CBR"), preset = text(s, "preset"), profile = text(s, "profile");
	int64_t rate = int64_t(num(s, "bitrate", 6000)) * 1000, top = int64_t(num(s, "max_bitrate", 0)) * 1000;
	double key = num(s, "keyint_sec", 2);
	x->gop_size = key > 0 ? int(std::lround(key * fps)) : int(std::lround(fps * 4));
	int quality = whole(s, rc == "CRF" ? "crf" : rc == "ICQ" ? "icq_quality" : m.brand == Maker::vaapi ? "qp" : "cqp", 20);
	bool constant = rc == "CQP" || rc == "CRF" || rc == "CQVBR" || rc == "ICQ", lossless = rc == "Lossless" || rc == "lossless";
	x->max_b_frames = whole(s, m.brand == Maker::intel ? "bframes" : "bf", m.brand == Maker::nvidia ? 2 : m.brand == Maker::cpu ? -1 : 0);
	if (!constant && !lossless) {
		x->bit_rate = rate;
		x->rc_max_rate = rc == "CBR" ? rate : top > 0 ? top : rate * 3 / 2;
		x->rc_buffer_size = int(flag(s, "use_bufsize") ? num(s, "buffer_size", double(rate) / 1000) * 1000 : double(rate));
	}
	// Sin pedirlo, FFmpeg usa el perfil main, que con los mismos kbps se ve peor.
	if (profile.empty() && x->codec_id == AV_CODEC_ID_H264 && (m.brand == Maker::nvidia || m.brand == Maker::amd))
		profile = "high";
	set("profile", profile);
	// QP constante: el mismo en todos los cuadros.
	if (constant)
		x->i_quant_factor = x->b_quant_factor = 1, x->i_quant_offset = x->b_quant_offset = 0;
	switch (m.brand) {
	case Maker::nvidia:
		set("preset", preset.empty() ? "p4" : preset);
		set("tune", lossless ? "lossless" : text(s, "tune", "hq"));
		set("rc", constant ? "constqp" : rc == "CBR" ? "cbr" : "vbr");
		if (constant)
			set("qp", std::to_string(quality));
		else
			set("multipass", text(s, "multipass", "disabled"));
		if (flag(s, "lookahead"))
			set("rc-lookahead", "20");
		if (flag(s, "adaptive_quantization", true))
			set("spatial-aq", "1");
		set("forced-idr", "1");
		set("delay", "0");
		break;
	case Maker::amd:
		set("usage", "transcoding");
		set("quality", preset.empty() ? "balanced" : preset);
		set("rc", constant ? "cqp" : rc == "CBR" ? "cbr" : "vbr_peak");
		if (constant)
			for (const char *k : {"qp_i", "qp_p", "qp_b"})
				set(k, std::to_string(quality));
		set("forced_idr", "1");
		break;
	case Maker::intel: {
		static const std::map<Str, const char *> SPEED = {{"TU1", "veryslow"}, {"TU2", "slower"}, {"TU3", "slow"}, {"TU4", "medium"}, {"TU5", "fast"}, {"TU6", "faster"}, {"TU7", "veryfast"}};
		auto i = SPEED.find(text(s, "target_usage", "TU4"));
		set("preset", i == SPEED.end() ? "medium" : i->second);
		if (constant)
			x->flags |= AV_CODEC_FLAG_QSCALE, x->global_quality = quality * FF_QP2LAMBDA;
		set("forced_idr", "1");
		set("async_depth", "2");
		break;
	}
	case Maker::vaapi:
		set("rc_mode", constant ? "CQP" : rc == "CBR" ? "CBR" : "VBR");
		if (constant)
			set("qp", std::to_string(quality));
		set("async_depth", "2");
		break;
	case Maker::cpu:
		if (Str(m.id) == "obs_x264") {
			set("preset", preset.empty() ? "veryfast" : preset);
			set("tune", text(s, "tune"));
			set("forced-idr", "1");
			if (rc == "CRF" || rc == "CQP")
				set("crf", std::to_string(quality));
			Str extra = text(s, "x264opts");
			std::replace(extra.begin(), extra.end(), ' ', ':');
			if (rc == "CBR")
				extra = "filler=1" + (extra.empty() ? "" : ":" + extra); // con nal-hrd=cbr no deja cambiar los kbps en marcha
			set("x264-params", extra);
		} else if (Str(m.id) == "ffmpeg_svt_av1") {
			set("preset", std::to_string(whole(s, "preset", 8)));
			if (constant)
				set("crf", std::to_string(quality));
			else
				x->rc_max_rate = 0;
			set("svtav1-params", rc == "CBR" ? "rc=2:pred-struct=1" : "");
		} else if (Str(m.id) == "ffmpeg_aom_av1") {
			set("usage", "realtime");
			set("cpu-used", std::to_string(whole(s, "preset", 8)));
			set("row-mt", "1");
			if (constant)
				set("crf", std::to_string(quality));
		} else
			x->rc_max_rate = 0;
		std::istringstream more(text(s, "ffmpeg_opts"));
		for (Str o; more >> o;)
			if (size_t at = o.find('='); at != Str::npos)
				set(o.substr(0, at).c_str(), o.substr(at + 1));
	}
}
void VideoEncoder::start(const std::shared_ptr<FeedBase> &f)
{
	feed = f;
	feed->users++;
	{
		std::lock_guard<std::mutex> l(feed->lock);
		feed->encoders.push_back(this);
	}
	thread = std::thread([this] { run(); });
}
bool VideoEncoder::open(Canvas &c, const Str &kind, int w, int h, int part, const json &settings, Str &why)
{
	const Maker *m = maker_of(kind);
	const AVCodec *codec = m ? avcodec_find_encoder_by_name(m->lib) : nullptr;
	bool lossless = text(settings, "rate_control") == "Lossless" || text(settings, "rate_control") == "lossless";
	bool nvidia = m && m->brand == Maker::nvidia && Str(m->codec) != "av1" && !lossless && !flag(settings, "lookahead");
	if (m && (m->brand == Maker::intel || nvidia)) {
		divide = std::max(1, part), fps = world.fps, den = world.den;
		auto f = feed_for(c, w, h, nvidia);
		if (f)
			direct = (nvidia ? open_nvidia : open_intel)(m->codec, w, h, fps, den * divide, settings, why);
		if (direct) {
			// Solo describe el video a quien lo guarda o lo envía.
			ctx = avcodec_alloc_context3(nullptr);
			ctx->codec_type = AVMEDIA_TYPE_VIDEO, ctx->codec_id = Str(m->codec) == "hevc" ? AV_CODEC_ID_HEVC : Str(m->codec) == "av1" ? AV_CODEC_ID_AV1 : AV_CODEC_ID_H264;
			ctx->width = w, ctx->height = h, ctx->pix_fmt = AV_PIX_FMT_NV12, ctx->time_base = {den * divide, fps}, ctx->framerate = {fps, den * divide};
			ctx->color_primaries = AVCOL_PRI_BT709, ctx->color_trc = AVCOL_TRC_BT709, ctx->colorspace = AVCOL_SPC_BT709, ctx->color_range = AVCOL_RANGE_MPEG;
			ctx->bit_rate = int64_t(whole(settings, "bitrate", 6000)) * 1000;
			ctx->extradata_size = int(direct->extra.size());
			ctx->extradata = static_cast<uint8_t *>(av_mallocz(direct->extra.size() + AV_INPUT_BUFFER_PADDING_SIZE));
			memcpy(ctx->extradata, direct->extra.data(), direct->extra.size());
			adapts = nvidia;
			start(f);
			return true;
		}
		if (!nvidia) {
			why = Str("No pude abrir ") + m->name + ": " + why;
			return false;
		}
		note(Level::info, "%s no abre directo: %s", m->name, why.c_str());
	}
	if (!codec) {
		why = "Ese codificador no está disponible en este equipo.";
		return false;
	}
	divide = std::max(1, part), fps = world.fps, den = world.den;
	// Primero sin sacar la imagen de la tarjeta. Si la que comprime es otra, pasa por la RAM.
	for (bool card : {true, false}) {
		if (card && m->brand != Maker::nvidia && m->brand != Maker::amd)
			continue;
		auto f = feed_for(c, w, h, card);
		if (!f)
			continue;
		ctx = avcodec_alloc_context3(codec);
		ctx->width = w, ctx->height = h;
		ctx->time_base = {den * divide, fps}, ctx->framerate = {fps, den * divide};
		ctx->pix_fmt = Str(m->id) == "ffmpeg_svt_av1" || Str(m->id) == "ffmpeg_aom_av1" || Str(m->id) == "ffmpeg_openh264" ? AV_PIX_FMT_YUV420P : AV_PIX_FMT_NV12;
		ctx->color_primaries = AVCOL_PRI_BT709, ctx->color_trc = AVCOL_TRC_BT709, ctx->colorspace = AVCOL_SPC_BT709, ctx->color_range = AVCOL_RANGE_MPEG;
		ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		if (card) {
			ctx->pix_fmt = AV_PIX_FMT_D3D11, ctx->sw_pix_fmt = AV_PIX_FMT_NV12;
			ctx->hw_frames_ctx = av_buffer_ref(card_frames(*f));
		} else if (m->brand == Maker::vaapi && (vaapi = vaapi_device())) {
			ctx->hw_frames_ctx = av_hwframe_ctx_alloc(vaapi);
			auto *x = reinterpret_cast<AVHWFramesContext *>(ctx->hw_frames_ctx->data);
			x->format = AV_PIX_FMT_VAAPI, x->sw_format = AV_PIX_FMT_NV12, x->width = w, x->height = h, x->initial_pool_size = 12;
			av_hwframe_ctx_init(ctx->hw_frames_ctx);
			ctx->pix_fmt = AV_PIX_FMT_VAAPI;
		}
		AVDictionary *d = nullptr;
		options(*m, ctx, &d, settings, double(fps) / den / divide);
		int r = avcodec_open2(ctx, codec, &d);
		for (AVDictionaryEntry *e = nullptr; (e = av_dict_get(d, "", e, AV_DICT_IGNORE_SUFFIX));)
			note(Level::warning, "%s no usó la opción %s=%s", m->name, e->key, e->value);
		av_dict_free(&d);
		if (r >= 0) {
			if (m->brand != Maker::cpu)
				note(Level::info, "%s: el video %s", m->name, card ? "se comprime sin salir de la tarjeta" : "pasa por la RAM antes de comprimirse");
			full = ctx->bit_rate, full_top = ctx->rc_max_rate, full_buffer = ctx->rc_buffer_size;
			adapts = full > 0 && full_buffer > 0 && (m->brand == Maker::nvidia || Str(m->id) == "obs_x264");
			start(f);
			return true;
		}
		why = Str("No pude abrir ") + m->name + ": " + problem(r);
		avcodec_free_context(&ctx);
	}
	return false;
}
VideoEncoder::~VideoEncoder()
{
	if (feed) {
		std::lock_guard<std::mutex> l(feed->lock);
		std::erase(feed->encoders, this);
		feed->users--;
	}
	{
		std::lock_guard<std::mutex> l(queue_lock);
		alive = false;
	}
	news.notify_all();
	if (thread.joinable())
		thread.join();
	avcodec_free_context(&ctx);
	av_buffer_unref(&vaapi);
}
void VideoEncoder::push(const Frame &f, uint64_t ts)
{
	{
		std::lock_guard<std::mutex> l(queue_lock);
		// El codificador no alcanza: se salta un cuadro en vez de acumular atraso y memoria.
		if (queue.size() >= 8) {
			pace.skipped++;
			return;
		}
		queue.push_back({f, ts});
	}
	news.notify_one();
}
void VideoEncoder::sending(const void *who, uint64_t due)
{
	std::lock_guard<std::mutex> l(sends_lock);
	if (due == GONE)
		sends.erase(who);
	else
		sends[who].due = due;
}
bool VideoEncoder::rate(double part)
{
	if (direct)
		return direct->rate(part);
	// libavcodec mira estos valores en cada cuadro.
	ctx->bit_rate = int64_t(double(full) * part), ctx->rc_max_rate = int64_t(double(full_top) * part), ctx->rc_buffer_size = int(double(full_buffer) * part);
	return true;
}
void VideoEncoder::adapt()
{
	uint64_t now = now_ns();
	if (!adapts || now - looked < SEC / 2)
		return;
	looked = now;
	size_t all, behind = 0, fine = 0;
	double growth = 1;
	{
		std::lock_guard<std::mutex> l(sends_lock);
		all = sends.size();
		for (auto &[_, s] : sends) {
			double late = s.due && now > s.due ? double(now - s.due) / SEC : 0;
			// Cuánto se atrasó en el último segundo. Si ya se está poniendo al día, un bajón corto se pasa solo.
			double grew = late - s.late[1];
			s.late[1] = s.late[0], s.late[0] = late;
			if (late > 0.8 && grew > -0.05)
				behind++, growth = std::min(growth, grew);
			fine += late < 0.4;
		}
	}
	double next = share;
	// Si solo falla un destino, el problema es suyo: los demás no pierden calidad.
	bool strained = behind * 2 > all;
	strain = strained ? strain + 1 : 0;
	if (strained) {
		calm = 0;
		if (strain < 2 || now - changed < 4 * SEC)
			return;
		if (raised && now - raised < 15 * SEC)
			patience = std::min(patience * 2, 120 * SEC);
		// Lo que de verdad está pasando, y un poco menos para ponerse al día.
		next = std::max(0.3, share * std::clamp((1 - growth) * 0.85, 0.4, 0.85));
	} else if (fine < all) {
		calm = 0;
	} else if (!calm) {
		calm = now;
	} else if (share < 1 && now - calm > patience) {
		next = std::min(1.0, share * 1.2), raised = calm = now;
	} else if (share >= 1 && now - calm > 300 * SEC) {
		patience = 10 * SEC;
	}
	if (next == share)
		return;
	if (!rate(next)) {
		adapts = false;
		return;
	}
	note(Level::info, "el video del directo pasa al %d %% de sus kbps", int(std::lround(next * 100)));
	if (next < share && (!told || now - told > 600 * SEC)) {
		told = now;
		event("aviso", {{"texto", "Tu internet no alcanza. Bajé la calidad del directo para que no se corte; vuelve sola cuando mejore."}});
	}
	share = next, changed = now;
}
void VideoEncoder::run()
{
	name_thread("nora-comprime");
	for (;;) {
		std::pair<Frame, uint64_t> f;
		{
			std::unique_lock<std::mutex> l(queue_lock);
			news.wait(l, [&] { return !queue.empty() || !alive; });
			if (!alive)
				return;
			f = std::move(queue.front());
			queue.pop_front();
		}
		adapt();
		if (!first)
			first = f.second;
		int64_t index = int64_t(std::llround(double(f.second - first) * fps / den / 1e9));
		if (index % divide || index / divide <= last)
			continue;
		// Si Windows o el equipo se demoraron, se repite el cuadro anterior: el video queda siempre parejo.
		bool ok = true;
		size_t waiting;
		{
			std::lock_guard<std::mutex> l(queue_lock);
			waiting = queue.size();
		}
		if (before && waiting < 4 && index / divide - last <= fps / den)
			while (ok && last + 1 < index / divide)
				ok = encode(before, ++last);
		last = index / divide;
		before = f.first;
		if (!ok || !encode(f.first, last)) {
			fail("Falló el codificador de video.");
			return;
		}
	}
}
void VideoEncoder::hand(const std::shared_ptr<AVPacket> &p)
{
	auto when = [&](int64_t t) { return int64_t(first / 1000) + t * divide * den * 1000000 / fps; };
	Coded c{p, when(p->pts), when(p->dts), true, bool(p->flags & AV_PKT_FLAG_KEY), 0, 0};
	give(c);
}
bool VideoEncoder::encode(const Frame &in, int64_t index)
{
	if (direct) {
		std::vector<std::shared_ptr<AVPacket>> out;
		if (!direct->encode(*in, index, want_key.exchange(false), out))
			return false;
		count++;
		for (auto &p : out)
			hand(p);
		return true;
	}
	Frame f = new_frame();
	if (ctx->pix_fmt == AV_PIX_FMT_VAAPI) {
		if (av_hwframe_get_buffer(ctx->hw_frames_ctx, f.get(), 0) < 0 || av_hwframe_transfer_data(f.get(), in.get(), 0) < 0)
			return false;
	} else if (ctx->pix_fmt == AV_PIX_FMT_YUV420P) {
		f->format = AV_PIX_FMT_YUV420P, f->width = in->width, f->height = in->height;
		if (av_frame_get_buffer(f.get(), 0) < 0)
			return false;
		for (int y = 0; y < in->height; y++)
			memcpy(f->data[0] + y * f->linesize[0], in->data[0] + y * in->linesize[0], size_t(in->width));
		for (int y = 0; y < in->height / 2; y++) {
			const uint8_t *s = in->data[1] + y * in->linesize[1];
			uint8_t *u = f->data[1] + y * f->linesize[1], *v = f->data[2] + y * f->linesize[2];
			for (int i = 0; i < in->width / 2; i++)
				u[i] = s[2 * i], v[i] = s[2 * i + 1];
		}
	} else if (av_frame_ref(f.get(), in.get()) < 0)
		return false;
	f->pts = index;
	f->color_primaries = ctx->color_primaries, f->color_trc = ctx->color_trc, f->colorspace = ctx->colorspace, f->color_range = ctx->color_range;
	if (want_key.exchange(false))
		f->pict_type = AV_PICTURE_TYPE_I, f->flags |= AV_FRAME_FLAG_KEY;
	int r = avcodec_send_frame(ctx, f.get());
	if (r < 0) {
		note(Level::error, "el codificador de video falló: %s", problem(r).c_str());
		return false;
	}
	count++;
	for (;;) {
		std::shared_ptr<AVPacket> p(av_packet_alloc(), [](AVPacket *x) { av_packet_free(&x); });
		r = avcodec_receive_packet(ctx, p.get());
		if (r == AVERROR(EAGAIN) || r == AVERROR_EOF)
			return true;
		if (r < 0)
			return false;
		hand(p);
	}
}
uint64_t frames_of(const Encoder &e)
{
	auto *v = dynamic_cast<const VideoEncoder *>(&e);
	return v ? v->count.load() : 0;
}

/// Un codificador ya abierto con las mismas opciones, o uno nuevo.
template<typename F> static std::shared_ptr<Encoder> shared(const Str &key, F make)
{
	static std::mutex lock;
	static std::map<Str, std::weak_ptr<Encoder>> open;
	std::lock_guard<std::mutex> l(lock);
	std::erase_if(open, [](auto &x) { return x.second.expired(); });
	if (auto e = open[key].lock())
		return e;
	std::shared_ptr<Encoder> e = make();
	open[key] = e;
	return e;
}
std::shared_ptr<Encoder> video_encoder(const Str &canvas, const Str &kind, int w, int h, int divide, const json &settings)
{
	Canvas &c = canvas_of(canvas);
	w = w ? w : c.w, h = h ? h : c.h;
	return shared("v" + canvas + "|" + kind + "|" + std::to_string(w) + "x" + std::to_string(h) + "/" + std::to_string(divide) + settings.dump(), [&]() -> std::shared_ptr<Encoder> {
		auto e = std::make_shared<VideoEncoder>();
		Str why;
		if (!e->open(c, kind, w, h, divide, settings, why))
			throw Problem{why};
		return e;
	});
}

// ---- Sonido
class AudioEncoder : public Encoder, public Listener {
public:
	int track = 0;
	bool open(const Str &kind, int t, int kbps)
	{
		track = t;
		const Voice *v = nullptr;
		for (const Voice &x : AUDIO)
			if (kind == x.id)
				v = &x;
		const AVCodec *c = v ? avcodec_find_encoder_by_name(v->lib) : nullptr;
		if (!c)
			return false;
		ctx = avcodec_alloc_context3(c);
		ctx->sample_rate = RATE, ctx->time_base = {1, RATE};
		av_channel_layout_default(&ctx->ch_layout, 2);
		ctx->sample_fmt = v->want;
		ctx->bit_rate = kbps * 1000;
		if (v->want == AV_SAMPLE_FMT_S32 || v->want == AV_SAMPLE_FMT_S32P)
			ctx->bits_per_raw_sample = 24;
		ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		if (avcodec_open2(ctx, c, nullptr) < 0)
			return false;
		size = ctx->frame_size > 0 ? ctx->frame_size : BLOCK;
		listen(this);
		return true;
	}
	~AudioEncoder() override
	{
		unlisten(this);
		avcodec_free_context(&ctx);
	}
	void hear(const float *const mix[TRACKS], int n, uint64_t ts) override
	{
		if (!first)
			first = ts;
		const float *m = mix[track];
		held.insert(held.end(), m, m + n * 2);
		while (int(held.size()) >= size * 2) {
			encode();
			held.erase(held.begin(), held.begin() + size * 2);
		}
	}

private:
	void encode()
	{
		Frame f = new_frame();
		f->format = ctx->sample_fmt, f->nb_samples = size, f->sample_rate = RATE;
		av_channel_layout_copy(&f->ch_layout, &ctx->ch_layout);
		if (av_frame_get_buffer(f.get(), 0) < 0)
			return;
		for (int i = 0; i < size * 2; i++) {
			float s = std::clamp(held[size_t(i)], -1.f, 1.f);
			int c = i & 1, k = i / 2;
			switch (ctx->sample_fmt) {
			case AV_SAMPLE_FMT_FLTP: reinterpret_cast<float *>(f->data[c])[k] = held[size_t(i)]; break;
			case AV_SAMPLE_FMT_FLT: reinterpret_cast<float *>(f->data[0])[i] = held[size_t(i)]; break;
			case AV_SAMPLE_FMT_S16: reinterpret_cast<int16_t *>(f->data[0])[i] = int16_t(std::lrint(s * 32767)); break;
			case AV_SAMPLE_FMT_S32: reinterpret_cast<int32_t *>(f->data[0])[i] = int32_t(std::lrint(double(s) * 8388607)) * 256; break;
			case AV_SAMPLE_FMT_S32P: reinterpret_cast<int32_t *>(f->data[c])[k] = int32_t(std::lrint(double(s) * 8388607)) * 256; break;
			default: break;
			}
		}
		f->pts = at, at += size;
		if (avcodec_send_frame(ctx, f.get()) < 0)
			return;
		for (;;) {
			std::shared_ptr<AVPacket> p(av_packet_alloc(), [](AVPacket *x) { av_packet_free(&x); });
			if (avcodec_receive_packet(ctx, p.get()) < 0)
				return;
			int64_t t = int64_t(first / 1000) + p->pts * 1000000 / RATE;
			Coded c{p, t, t, false, true, 0, 0};
			give(c);
		}
	}
	std::vector<float> held;
	int size = BLOCK;
	int64_t at = 0;
	uint64_t first = 0;
};
std::shared_ptr<Encoder> audio_encoder(const Str &kind, int track, int kbps)
{
	return shared("a" + kind + "|" + std::to_string(track) + "|" + std::to_string(kbps), [&]() -> std::shared_ptr<Encoder> {
		auto e = std::make_shared<AudioEncoder>();
		if (!e->open(kind, track, kbps))
			throw Problem{"Ese formato de sonido no está disponible."};
		return e;
	});
}
