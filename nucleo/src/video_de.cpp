#include "video_de.h"
#include "imagenes.h"
extern "C" {
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#include <cstring>

Loader::~Loader() { sws_freeContext(sws); }
static bool direct(int f)
{
	switch (f) {
	case AV_PIX_FMT_NV12: case AV_PIX_FMT_YUV420P: case AV_PIX_FMT_YUVJ420P: case AV_PIX_FMT_YUV422P: case AV_PIX_FMT_YUVJ422P: case AV_PIX_FMT_YUV444P: case AV_PIX_FMT_YUVJ444P: case AV_PIX_FMT_YUYV422: case AV_PIX_FMT_UYVY422: case AV_PIX_FMT_BGRA: case AV_PIX_FMT_BGR0:
		return true;
	default: return false;
	}
}
Frame Loader::ready(const Frame &in)
{
	Frame f = in;
	if (f->hw_frames_ctx) {
		Frame down = new_frame();
		if (av_hwframe_transfer_data(down.get(), f.get(), 0) < 0)
			return nullptr;
		av_frame_copy_props(down.get(), f.get());
		f = down;
	}
	bool alpha = false;
	if (const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(AVPixelFormat(f->format)))
		alpha = d->flags & AV_PIX_FMT_FLAG_ALPHA;
	if (direct(f->format) && !alpha)
		return f;
	Frame to = new_frame();
	to->width = f->width, to->height = f->height, to->format = alpha ? AV_PIX_FMT_BGRA : AV_PIX_FMT_NV12;
	if (const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(AVPixelFormat(f->format)); d && (d->flags & AV_PIX_FMT_FLAG_RGB))
		to->format = AV_PIX_FMT_BGRA;
	if (av_frame_get_buffer(to.get(), 0) < 0)
		return nullptr;
	sws = sws_getCachedContext(sws, f->width, f->height, AVPixelFormat(f->format), to->width, to->height, AVPixelFormat(to->format), SWS_BILINEAR, nullptr, nullptr, nullptr);
	if (!sws)
		return nullptr;
	if (to->format == AV_PIX_FMT_BGRA) {
		// Hacia RGB hay que decirle qué matriz y qué rango trae el video.
		int cs = f->colorspace == AVCOL_SPC_UNSPECIFIED ? (f->height >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601) : f->colorspace;
		sws_setColorspaceDetails(sws, sws_getCoefficients(cs), f->color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(SWS_CS_ITU709), 1, 0, 1 << 16, 1 << 16);
	}
	sws_scale(sws, f->data, f->linesize, 0, f->height, to->data, to->linesize);
	av_frame_copy_props(to.get(), f.get());
	if (alpha)
		for (int y = 0; y < to->height; y++)
			premultiply(to->data[0] + y * to->linesize[0], size_t(to->width), linear_alpha ? Alpha::linear : Alpha::screen);
	return to;
}
Shot Loader::load(const Frame &f, const Str &space, const Str &range)
{
	int w = f->width, h = f->height, k = f->format;
	if (w < 1 || h < 1)
		return {};
	if (k != kind || !plane[0] || (out && (out->w != w || out->h != h)) || (!out && plane[0]->w != w))
		plane[0] = plane[1] = plane[2] = out = nullptr, kind = k;
	auto up = [&](int i, int pw, int ph, Format as) {
		// Una fila al revés viene con el paso negativo.
		const uint8_t *data = f->data[i];
		int stride = f->linesize[i];
		std::vector<uint8_t> flat;
		if (stride < 0) {
			size_t row = size_t(-stride);
			flat.resize(row * size_t(ph));
			for (int y = 0; y < ph; y++)
				memcpy(&flat[row * size_t(y)], data + long(y) * stride, row);
			data = flat.data(), stride = int(row);
		}
		if (!plane[i] || plane[i]->w != pw || plane[i]->h != ph)
			plane[i] = gpu().create(pw, ph, as, false, data, stride);
		else
			gpu().update(*plane[i], data, stride);
		return bool(plane[i]);
	};
	if (k == AV_PIX_FMT_BGRA || k == AV_PIX_FMT_BGR0)
		return up(0, w, h, Format::bgra) ? Shot{plane[0], k == AV_PIX_FMT_BGR0} : Shot{};
	const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(AVPixelFormat(k));
	bool packed = k == AV_PIX_FMT_YUYV422 || k == AV_PIX_FMT_UYVY422, ok;
	int cw = AV_CEIL_RSHIFT(w, d->log2_chroma_w), ch = AV_CEIL_RSHIFT(h, d->log2_chroma_h);
	if (packed)
		ok = up(0, (w + 1) / 2, h, Format::rgba);
	else if (k == AV_PIX_FMT_NV12)
		ok = up(0, w, h, Format::r8) && up(1, cw, ch, Format::rg8);
	else
		ok = up(0, w, h, Format::r8) && up(1, cw, ch, Format::r8) && up(2, cw, ch, Format::r8);
	if (!ok)
		return {};
	if (!out)
		out = gpu().create(w, h, Format::bgra, true);
	if (!out)
		return {};
	bool full = range == "full" || range == "2" || ((range.empty() || range == "default" || range == "0") && (f->color_range == AVCOL_RANGE_JPEG || k == AV_PIX_FMT_YUVJ420P || k == AV_PIX_FMT_YUVJ422P || k == AV_PIX_FMT_YUVJ444P));
	bool sd = space == "601" || ((space.empty() || space == "default") && (f->colorspace == AVCOL_SPC_SMPTE170M || f->colorspace == AVCOL_SPC_BT470BG || (f->colorspace == AVCOL_SPC_UNSPECIFIED && h < 720)));
	// Matriz según los pesos del rojo y del azul de cada norma.
	double kr = sd ? 0.299 : 0.2126, kb = sd ? 0.114 : 0.0722, kg = 1 - kr - kb, y = full ? 1 : 255.0 / 219, c = full ? 1 : 255.0 / 224, off = full ? 0 : -16.0 / 255 * y, mid = -128.0 / 255;
	double rv = 2 * (1 - kr) * c, bu = 2 * (1 - kb) * c, gu = -2 * (1 - kb) * kb / kg * c, gv = -2 * (1 - kr) * kr / kg * c;
	gpu().target(*out);
	Draw dr{packed ? shaders::from_packed : k == AV_PIX_FMT_NV12 ? shaders::from_nv12 : shaders::from_i420, {plane[0].get(), plane[1].get(), plane[2].get()}, Quad::rect(0, 0, float(w), float(h))};
	dr.p = {float(y), 0, float(rv), float(off + rv * mid), float(y), float(gu), float(gv), float(off + (gu + gv) * mid), float(y), float(bu), 0, float(off + bu * mid), k == AV_PIX_FMT_UYVY422 ? 1.f : 0.f, float(w)};
	dr.blend = Blend::none, dr.linear = false, dr.smooth = !packed;
	gpu().draw(dr);
	return {out, true};
}
