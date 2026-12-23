// Compresión con la gráfica de Intel, por su biblioteca libre libvpl (MIT).
#include "directo.h"
#ifdef _WIN32
#include <algorithm>
#include <cstring>
#include <deque>
#include <vpl/mfx.h>

namespace intel {
constexpr mfxU32 CLOCK = 90000;
static mfxU16 up(int v, int to) { return mfxU16((v + to - 1) / to * to); }

/// Encabezado de secuencia de AV1: es el primer bloque de tipo 1 del primer cuadro.
static std::vector<uint8_t> av1_header(const uint8_t *p, size_t n)
{
	for (size_t i = 0; i < n;) {
		size_t start = i;
		int type = p[i] >> 3 & 15;
		bool more = p[i] & 4, sized = p[i] & 2;
		i += more ? 2 : 1;
		if (!sized)
			return {};
		uint64_t len = 0;
		for (int k = 0; k < 8 && i < n; k++) {
			uint8_t b = p[i++];
			len |= uint64_t(b & 127) << (7 * k);
			if (!(b & 128))
				break;
		}
		if (len > n - i)
			return {};
		i += size_t(len);
		if (type == 1)
			return {p + start, p + i};
	}
	return {};
}

class Encoder : public Direct {
public:
	int w = 0, h = 0, fps = 60, den = 1;
	~Encoder() override
	{
		if (session) {
			MFXVideoENCODE_Close(session);
			MFXClose(session);
		}
		if (loader)
			MFXUnload(loader);
	}
	bool open(const Str &codec, const json &s, Str &why)
	{
		mfxU32 id = codec == "hevc" ? MFX_CODEC_HEVC : codec == "av1" ? MFX_CODEC_AV1 : MFX_CODEC_AVC;
		loader = MFXLoad();
		if (!loader)
			return why = "falta la biblioteca de Intel", false;
		auto want = [&](const char *name, mfxU32 v) {
			mfxVariant x = {};
			x.Type = MFX_VARIANT_TYPE_U32, x.Data.U32 = v;
			MFXSetConfigFilterProperty(MFXCreateConfig(loader), reinterpret_cast<const mfxU8 *>(name), x);
		};
		want("mfxImplDescription.Impl", MFX_IMPL_TYPE_HARDWARE);
		want("mfxImplDescription.VendorID", 0x8086);
		want("mfxImplDescription.AccelerationMode", MFX_ACCEL_MODE_VIA_D3D11);
		mfxStatus r = MFXCreateSession(loader, 0, &session);
		if (r < 0)
			return session = nullptr, why = "este equipo no tiene Quick Sync (" + std::to_string(r) + ")", false;

		mfxVideoParam p = {};
		mfxInfoMFX &m = p.mfx;
		m.CodecId = id;
		m.FrameInfo.FourCC = MFX_FOURCC_NV12, m.FrameInfo.ChromaFormat = MFX_CHROMAFORMAT_YUV420, m.FrameInfo.PicStruct = MFX_PICSTRUCT_PROGRESSIVE;
		m.FrameInfo.Width = up(w, 16), m.FrameInfo.Height = up(h, 16), m.FrameInfo.CropW = mfxU16(w), m.FrameInfo.CropH = mfxU16(h);
		m.FrameInfo.FrameRateExtN = mfxU32(fps), m.FrameInfo.FrameRateExtD = mfxU32(den), m.FrameInfo.AspectRatioW = m.FrameInfo.AspectRatioH = 1;
		p.IOPattern = MFX_IOPATTERN_IN_SYSTEM_MEMORY;
		p.AsyncDepth = 1;
		Str usage = text(s, "target_usage", "TU4"), rc = text(s, "rate_control", "CBR"), profile = text(s, "profile");
		m.TargetUsage = mfxU16(std::clamp(usage.size() == 3 ? usage[2] - '0' : 4, 1, 7));
		if (id == MFX_CODEC_AVC)
			m.CodecProfile = profile == "baseline" ? MFX_PROFILE_AVC_BASELINE : profile == "main" ? MFX_PROFILE_AVC_MAIN : MFX_PROFILE_AVC_HIGH;
		else
			m.CodecProfile = id == MFX_CODEC_HEVC ? MFX_PROFILE_HEVC_MAIN : MFX_PROFILE_AV1_MAIN;
		double key = num(s, "keyint_sec");
		m.GopPicSize = mfxU16(std::clamp<long>(key > 0 ? std::lround(key * fps / den) : fps * 4L / den, 1, 65000));
		m.GopRefDist = mfxU16(std::clamp(whole(s, "bframes"), 0, 3) + 1);
		if (profile == "baseline")
			m.GopRefDist = 1;
		m.GopOptFlag = MFX_GOP_CLOSED;
		m.IdrInterval = id == MFX_CODEC_HEVC ? 1 : 0; // cada cuadro clave permite empezar a ver desde ahí
		if (rc == "CQP") {
			int q = std::clamp(whole(s, "cqp", 23), 1, 51) * (id == MFX_CODEC_AV1 ? 4 : 1);
			m.RateControlMethod = MFX_RATECONTROL_CQP;
			m.QPI = m.QPP = m.QPB = mfxU16(q);
		} else if (rc == "ICQ") {
			m.RateControlMethod = MFX_RATECONTROL_ICQ;
			m.ICQQuality = mfxU16(std::clamp(whole(s, "icq_quality", 23), 1, 51));
		} else {
			int rate = std::max(50, whole(s, "bitrate", 6000)), top = rc == "VBR" ? std::max(rate, whole(s, "max_bitrate", rate)) : rate;
			// Los campos son de 16 bits: con tasas grandes se cuentan de a varios.
			int by = top / 60000 + 1;
			m.BRCParamMultiplier = mfxU16(by);
			m.RateControlMethod = rc == "VBR" ? MFX_RATECONTROL_VBR : MFX_RATECONTROL_CBR;
			m.TargetKbps = mfxU16(rate / by), m.MaxKbps = mfxU16(top / by);
			m.BufferSizeInKB = mfxU16(std::max(1, top / 8 / by)), m.InitialDelayInKB = mfxU16(m.BufferSizeInKB / 2);
		}
		mfxExtVideoSignalInfo color = {};
		color.Header = {MFX_EXTBUFF_VIDEO_SIGNAL_INFO, sizeof color};
		color.VideoFormat = 5, color.ColourDescriptionPresent = 1, color.ColourPrimaries = color.TransferCharacteristics = color.MatrixCoefficients = 1;
		mfxExtCodingOption2 flat = {};
		flat.Header = {MFX_EXTBUFF_CODING_OPTION2, sizeof flat};
		flat.BRefType = MFX_B_REF_OFF; // con los cuadros B sueltos basta uno de espera
		mfxExtBuffer *more[] = {&color.Header, &flat.Header};
		p.ExtParam = more, p.NumExtParam = 2;
		// Según la generación, el modo de bajo consumo es el único que hay o el que no hay: se prueba lo que elija el controlador y los dos.
		for (mfxU16 low : {mfxU16(MFX_CODINGOPTION_UNKNOWN), mfxU16(MFX_CODINGOPTION_ON), mfxU16(MFX_CODINGOPTION_OFF)}) {
			mfxVideoParam q = p;
			q.mfx.LowPower = low;
			r = MFXVideoENCODE_Query(session, &q, &q);
			if (r >= 0 && (r = MFXVideoENCODE_Init(session, &q)) >= 0)
				break;
		}
		if (r < 0)
			return why = "Quick Sync no aceptó estas opciones (" + std::to_string(r) + ")", false;

		// Cómo quedó de verdad, y los encabezados.
		uint8_t sps[1024], pps[1024], vps[1024];
		mfxExtCodingOptionSPSPPS x = {};
		x.Header = {MFX_EXTBUFF_CODING_OPTION_SPSPPS, sizeof x};
		x.SPSBuffer = sps, x.PPSBuffer = pps, x.SPSBufSize = sizeof sps, x.PPSBufSize = sizeof pps;
		mfxExtCodingOptionVPS v = {};
		v.Header = {MFX_EXTBUFF_CODING_OPTION_VPS, sizeof v};
		v.VPSBuffer = vps, v.VPSBufSize = sizeof vps;
		mfxExtBuffer *heads[] = {&x.Header, &v.Header};
		mfxVideoParam got = {};
		got.ExtParam = heads, got.NumExtParam = mfxU16(id == MFX_CODEC_AVC ? 1 : id == MFX_CODEC_HEVC ? 2 : 0);
		if ((r = MFXVideoENCODE_GetVideoParam(session, &got)) < 0)
			return why = "Quick Sync no dio sus datos (" + std::to_string(r) + ")", false;
		if (id == MFX_CODEC_HEVC)
			extra.insert(extra.end(), vps, vps + v.VPSBufSize);
		if (id != MFX_CODEC_AV1)
			extra.insert(extra.end(), sps, sps + x.SPSBufSize), extra.insert(extra.end(), pps, pps + x.PPSBufSize);
		info = got.mfx.FrameInfo, wait = got.mfx.GopRefDist > 1 ? 1 : 0;
		data.resize(std::max<size_t>(size_t(got.mfx.BufferSizeInKB) * std::max<size_t>(1, got.mfx.BRCParamMultiplier) * 1000, size_t(w) * size_t(h) * 2));
		mfxFrameAllocRequest ask = {};
		MFXVideoENCODE_QueryIOSurf(session, &got, &ask);
		images.resize(std::max<size_t>(ask.NumFrameSuggested, 4) + 1);
		for (Image &i : images) {
			i.points.assign(size_t(info.Width) * info.Height * 3 / 2, 16);
			i.s.Info = info;
			i.s.Data.Y = i.points.data(), i.s.Data.UV = i.s.Data.Y + size_t(info.Width) * info.Height, i.s.Data.Pitch = info.Width;
		}
		if (id == MFX_CODEC_AV1) {
			// Aquí el encabezado solo viaja con un cuadro: se comprime uno vacío y se empieza de nuevo.
			Frame f = new_frame();
			f->format = AV_PIX_FMT_NV12, f->width = w, f->height = h;
			std::vector<std::shared_ptr<AVPacket>> out;
			if (av_frame_get_buffer(f.get(), 0) < 0)
				return false;
			memset(f->data[0], 16, size_t(f->linesize[0]) * size_t(h)), memset(f->data[1], 128, size_t(f->linesize[1]) * size_t(h / 2));
			encode(*f, 0, true, out);
			while (out.empty() && submit(nullptr, nullptr, out) == MFX_ERR_NONE) {}
			if (!out.empty())
				extra = av1_header(out[0]->data, size_t(out[0]->size));
			if (MFXVideoENCODE_Reset(session, &got) < 0)
				return why = "Quick Sync no pudo volver a empezar", false;
			order.clear();
		}
		return true;
	}
	bool encode(const AVFrame &f, int64_t index, bool key, std::vector<std::shared_ptr<AVPacket>> &out) override
	{
		Image *i = nullptr;
		for (Image &x : images)
			if (!x.s.Data.Locked)
				i = &x;
		if (!i)
			return false;
		for (int y = 0; y < h; y++)
			memcpy(i->s.Data.Y + size_t(y) * info.Width, f.data[0] + y * f.linesize[0], size_t(w));
		for (int y = 0; y < h / 2; y++)
			memcpy(i->s.Data.UV + size_t(y) * info.Width, f.data[1] + y * f.linesize[1], size_t(w));
		i->s.Data.TimeStamp = mfxU64(index) * CLOCK * mfxU64(den) / mfxU64(fps);
		order.push_back(index);
		mfxEncodeCtrl c = {};
		if (key)
			c.FrameType = MFX_FRAMETYPE_I | MFX_FRAMETYPE_REF | MFX_FRAMETYPE_IDR;
		mfxStatus r = submit(key ? &c : nullptr, &i->s, out);
		if (r < 0 && r != MFX_ERR_MORE_DATA)
			note(Level::error, "Quick Sync falló: %d", int(r));
		return r >= 0 || r == MFX_ERR_MORE_DATA;
	}

private:
	mfxStatus submit(mfxEncodeCtrl *c, mfxFrameSurface1 *s, std::vector<std::shared_ptr<AVPacket>> &out)
	{
		mfxBitstream b = {};
		b.Data = data.data(), b.MaxLength = mfxU32(data.size());
		mfxSyncPoint done = nullptr;
		mfxStatus r;
		for (int n = 0; (r = MFXVideoENCODE_EncodeFrameAsync(session, c, s, &b, &done)) == MFX_WRN_DEVICE_BUSY && n < 2000; n++)
			sleep_ms(1);
		if (r < 0 || !done)
			return r;
		while ((r = MFXVideoCORE_SyncOperation(session, done, 1000)) == MFX_WRN_IN_EXECUTION) {}
		if (r < 0)
			return r;
		std::shared_ptr<AVPacket> p(av_packet_alloc(), [](AVPacket *x) { av_packet_free(&x); });
		if (av_new_packet(p.get(), int(b.DataLength)) < 0)
			return MFX_ERR_MEMORY_ALLOC;
		memcpy(p->data, b.Data + b.DataOffset, b.DataLength);
		auto frames = [&](int64_t t) { return int64_t(std::llround(double(t) * fps / den / CLOCK)); };
		p->pts = frames(int64_t(b.TimeStamp));
		// Los controladores viejos no dan bien el orden de descompresión: se cuenta aquí, y nunca retrocede.
		p->dts = p->pts;
		if (!order.empty())
			p->dts = std::min(p->pts, order.front() - wait), order.pop_front();
		if (b.FrameType & (MFX_FRAMETYPE_IDR | MFX_FRAMETYPE_xIDR))
			p->flags |= AV_PKT_FLAG_KEY;
		out.push_back(p);
		return MFX_ERR_NONE;
	}
	struct Image {
		mfxFrameSurface1 s = {};
		std::vector<uint8_t> points;
	};
	mfxLoader loader = nullptr;
	mfxSession session = nullptr;
	mfxFrameInfo info = {};
	std::vector<Image> images;
	std::vector<uint8_t> data;
	std::deque<int64_t> order; // cuadros que entraron y no salieron
	int wait = 0;
};
}
std::unique_ptr<Direct> open_intel(const Str &codec, int w, int h, int fps, int den, const json &settings, Str &why)
{
	auto e = std::make_unique<intel::Encoder>();
	e->w = w, e->h = h, e->fps = std::max(1, fps), e->den = std::max(1, den);
	return e->open(codec, settings, why) ? std::move(e) : nullptr;
}
#else
std::unique_ptr<Direct> open_intel(const Str &, int, int, int, int, const json &, Str &) { return nullptr; } // en Linux, Intel va por VA-API
#endif
