// Color liso e imágenes. FFmpeg abre PNG, JPG, WEBP, GIF, BMP y lo demás.
#include "imagenes.h"
#include <algorithm>
#include <filesystem>
extern "C" {
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

void premultiply(uint8_t *p, size_t points, Alpha alpha)
{
	if (alpha == Alpha::apart)
		return;
	auto fill = [](bool linear) {
		std::vector<uint8_t> t(65536);
		for (int a = 0; a < 256; a++)
			for (int c = 0; c < 256; c++)
				t[size_t(a) << 8 | size_t(c)] = uint8_t(linear ? std::lrint(from_linear(to_linear(float(c) / 255) * float(a) / 255) * 255) : (c * a + 127) / 255);
		return t;
	};
	static const auto SCREEN = fill(false), LINEAR = fill(true);
	const auto &TABLE = alpha == Alpha::linear ? LINEAR : SCREEN;
	for (size_t i = 0; i < points; i++, p += 4) {
		if (p[3] == 255)
			continue;
		const uint8_t *t = &TABLE[size_t(p[3]) << 8];
		p[0] = t[p[0]], p[1] = t[p[1]], p[2] = t[p[2]];
	}
}

bool load_picture(const Str &path, Picture &out, Str &why, size_t most, Alpha alpha)
{
	AVFormatContext *f = nullptr;
	why = "No pude abrir la imagen.";
	if (path.empty() || avformat_open_input(&f, path.c_str(), nullptr, nullptr) < 0)
		return false;
	avformat_find_stream_info(f, nullptr);
	int s = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
	const AVCodec *c = s >= 0 ? avcodec_find_decoder(f->streams[s]->codecpar->codec_id) : nullptr;
	AVCodecContext *x = c ? avcodec_alloc_context3(c) : nullptr;
	SwsContext *sws = nullptr;
	AVPacket *p = av_packet_alloc();
	Frame d = new_frame();
	uint64_t t = 0;
	if (x && avcodec_parameters_to_context(x, f->streams[s]->codecpar) >= 0 && avcodec_open2(x, c, nullptr) >= 0) {
		AVRational tb = f->streams[s]->time_base;
		auto drain = [&] {
			while (avcodec_receive_frame(x, d.get()) >= 0 && out.frames.size() < most) {
				if (!out.w)
					out.w = d->width, out.h = d->height;
				sws = sws_getCachedContext(sws, d->width, d->height, AVPixelFormat(d->format), out.w, out.h, AV_PIX_FMT_BGRA, SWS_BICUBIC, nullptr, nullptr, nullptr);
				if (!sws)
					return;
				std::vector<uint8_t> b(size_t(out.w) * size_t(out.h) * 4);
				uint8_t *to[] = {b.data()};
				int stride[] = {out.w * 4};
				sws_scale(sws, d->data, d->linesize, 0, d->height, to, stride);
				premultiply(b.data(), size_t(out.w) * size_t(out.h), alpha);
				out.frames.push_back(std::move(b));
				t += std::max<uint64_t>(SEC / 100, uint64_t(double(d->duration) * av_q2d(tb) * 1e9));
				out.until.push_back(t);
			}
		};
		while (out.frames.size() < most && av_read_frame(f, p) >= 0) {
			if (p->stream_index == s && avcodec_send_packet(x, p) >= 0)
				drain();
			av_packet_unref(p);
		}
		avcodec_send_packet(x, nullptr);
		drain();
	}
	sws_freeContext(sws);
	av_packet_free(&p);
	avcodec_free_context(&x);
	avformat_close_input(&f);
	return !out.frames.empty();
}

class ColorSource : public Source {
	Tex tex;
	uint64_t mark = 0;
	bool dirty = true;
	void update() override { w = std::clamp(whole(settings, "width", 1920), 1, 8192), h = std::clamp(whole(settings, "height", 1080), 1, 8192), dirty = true; }
	Shot shoot(uint64_t) override
	{
		// Un color liso no necesita ocupar memoria de su tamaño, pero el recorte se calcula con él.
		if (dirty || !tex || tex->w != w || tex->h != h) {
			if (!tex || tex->w != w || tex->h != h)
				tex = gpu().create(w, h, Format::bgra, true);
			if (!tex)
				return {};
			gpu().target(*tex);
			paint_color(Quad::rect(0, 0, float(w), float(h)), color_of(uint32_t(num(settings, "color", 0xFFD1D1D1))), Blend::none);
			dirty = false, mark = new_mark();
		}
		return {tex, false, mark};
	}
};

class ImageSource : public Source {
	std::shared_ptr<Picture> picture;
	std::mutex lock;
	Tex tex;
	size_t at = SIZE_MAX;
	uint64_t since = 0, looked = 0, mark = 0;
	Str path;
	bool linear = false;
	std::filesystem::file_time_type stamp;
	void update() override
	{
		Str now = text(settings, "file");
		bool l = flag(settings, "linear_alpha");
		if (now == path && l == linear && picture)
			return;
		path = now, linear = l;
		load();
	}
	void load()
	{
		auto p = std::make_shared<Picture>();
		Str why;
		std::error_code e;
		stamp = std::filesystem::last_write_time(std::filesystem::path(std::u8string(path.begin(), path.end())), e);
		if (!path.empty() && !load_picture(path, *p, why, 600, linear ? Alpha::linear : Alpha::screen))
			event("aviso", {{"fuente", id}, {"texto", "No pude abrir la imagen de «" + name + "»."}});
		w = p->w, h = p->h;
		picture = p, tex = nullptr, at = SIZE_MAX, since = 0;
	}
	void shown(bool on) override
	{
		if (!flag(settings, "unload"))
			return;
		if (on && !picture)
			load();
		else if (!on)
			picture = nullptr, tex = nullptr;
	}
	Shot shoot(uint64_t now) override
	{
		// Si el archivo cambia en el disco, se vuelve a leer.
		if (now - looked > SEC) {
			looked = now;
			std::error_code e;
			auto t = std::filesystem::last_write_time(std::filesystem::path(std::u8string(path.begin(), path.end())), e);
			if (!e && t != stamp)
				load();
		}
		if (!picture || picture->frames.empty())
			return {};
		size_t want = 0;
		if (picture->frames.size() > 1) {
			if (!since)
				since = now;
			uint64_t t = (now - since) % picture->until.back();
			while (picture->until[want] <= t)
				want++;
		}
		if (want != at) {
			const auto &f = picture->frames[want];
			if (tex)
				gpu().update(*tex, f.data(), picture->w * 4);
			else
				tex = gpu().create(picture->w, picture->h, Format::bgra, false, f.data(), picture->w * 4);
			at = want, mark = new_mark();
			// Con una sola imagen ya está en la tarjeta: la copia de la RAM sobra.
			if (picture->frames.size() == 1)
				picture->frames[0] = std::vector<uint8_t>(1);
		}
		return {tex, false, mark};
	}
};

static Register color({"color_source_v3", "color_source", "Color", true, false, false, {{"color", 0xFFD1D1D1}, {"width", 1920}, {"height", 1080}},
	[](const json &, Source *) { return json::array({form::color("color", "Color", true), form::whole("width", "Ancho", 1, 4096), form::whole("height", "Alto", 1, 4096)}); }, maker<ColorSource>()});
static Register image({"image_source", "image_source", "Imagen", true, false, false, {{"file", ""}, {"unload", false}, {"linear_alpha", false}},
	[](const json &, Source *) { return json::array({form::path("file", "Archivo de imagen", "Imágenes (*.bmp *.tga *.png *.jpeg *.jpg *.jxr *.gif *.psd *.webp);;Todos los archivos (*.*)"), form::toggle("unload", "Descarga la imagen de la memoria cuando no se muestre"), form::toggle("linear_alpha", "Aplicar alfa en espacio lineal")}); }, maker<ImageSource>()});
