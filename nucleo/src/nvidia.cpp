// Compresión con la gráfica de NVIDIA, directo por la interfaz que trae su controlador. La cabecera es libre (MIT).
#include "video.h"
#ifdef _WIN32
#include <algorithm>
#include <deque>
#include <map>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <nvEncodeAPI.h>

using Microsoft::WRL::ComPtr;

namespace {
using Api = NV_ENCODE_API_FUNCTION_LIST;
const Api *api()
{
	static const Api *one = []() -> const Api * {
		HMODULE lib = LoadLibraryExW(L"nvEncodeAPI64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if (!lib)
			return nullptr;
		auto newest = reinterpret_cast<NVENCSTATUS(NVENCAPI *)(uint32_t *)>(reinterpret_cast<void *>(GetProcAddress(lib, "NvEncodeAPIGetMaxSupportedVersion")));
		auto make = reinterpret_cast<NVENCSTATUS(NVENCAPI *)(Api *)>(reinterpret_cast<void *>(GetProcAddress(lib, "NvEncodeAPICreateInstance")));
		uint32_t have = 0;
		if (!newest || !make || newest(&have) != NV_ENC_SUCCESS || have < (NVENCAPI_MAJOR_VERSION << 4 | NVENCAPI_MINOR_VERSION))
			return nullptr; // un controlador viejo: queda el camino por FFmpeg
		static Api f = {};
		f.version = NV_ENCODE_API_FUNCTION_LIST_VER;
		return make(&f) == NV_ENC_SUCCESS ? &f : nullptr;
	}();
	return one;
}
bool same(const GUID &a, const GUID &b) { return !memcmp(&a, &b, sizeof a); }
const GUID &guid_of(const Str &codec) { return codec == "hevc" ? NV_ENC_CODEC_HEVC_GUID : codec == "av1" ? NV_ENC_CODEC_AV1_GUID : NV_ENC_CODEC_H264_GUID; }

class Nvenc : public Direct {
public:
	int w = 0, h = 0, fps = 60, den = 1;
	~Nvenc() override
	{
		if (!enc)
			return;
		if (ready) {
			NV_ENC_PIC_PARAMS end = {};
			end.version = NV_ENC_PIC_PARAMS_VER, end.encodePicFlags = NV_ENC_PIC_FLAG_EOS;
			nv->nvEncEncodePicture(enc, &end);
		}
		for (Slot &s : slots) {
			free(s);
			if (s.output)
				nv->nvEncDestroyBitstreamBuffer(enc, s.output);
		}
		for (auto &[_, r] : known)
			if (r.id)
				nv->nvEncUnregisterResource(enc, r.id);
		nv->nvEncDestroyEncoder(enc);
	}
	/// Abre la sesión y mira si la tarjeta comprime en ese códec.
	bool session(const Str &codec, Str &why)
	{
		if (!nv)
			return why = "falta el controlador de NVIDIA, o es muy viejo", false;
		NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS o = {};
		o.version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER;
		o.device = own ? own.Get() : static_cast<ID3D11Device *>(gpu().device()), o.deviceType = NV_ENC_DEVICE_TYPE_DIRECTX, o.apiVersion = NVENCAPI_VERSION;
		if (!ok(nv->nvEncOpenEncodeSessionEx(&o, &enc), "abrir", why)) {
			// Aunque falle hay que cerrarla.
			if (enc)
				nv->nvEncDestroyEncoder(enc);
			enc = nullptr;
			return false;
		}
		uint32_t n = 0;
		nv->nvEncGetEncodeGUIDCount(enc, &n);
		std::vector<GUID> all(n);
		if (n)
			nv->nvEncGetEncodeGUIDs(enc, all.data(), n, &n);
		if (std::none_of(all.begin(), all.end(), [&](const GUID &g) { return same(g, guid_of(codec)); }))
			return why = "esta tarjeta no comprime en ese formato", false;
		return true;
	}
	/// Un acceso propio a la misma tarjeta. Con el del motor, NVENC lo ocupa mientras comprime cada grupo de cuadros: la captura y el
	/// dibujo esperan, se pierde una imagen y la siguiente salta. Los cuadros se comparten sin copiarlos.
	void apart()
	{
		ComPtr<IDXGIDevice> d;
		ComPtr<IDXGIAdapter> a;
		auto *main = static_cast<ID3D11Device *>(gpu().device());
		{
			Using u;
			if (!mark_drawn())
				return;
		}
		if (FAILED(main->QueryInterface(IID_PPV_ARGS(&d))) || FAILED(d->GetAdapter(&a)))
			return;
		if (FAILED(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &own, nullptr, nullptr)))
			return;
		if (ComPtr<IDXGIDevice> x; SUCCEEDED(own.As(&x)))
			x->SetGPUThreadPriority(7);
		// Hay tarjetas que no comparten imágenes NV12.
		D3D11_TEXTURE2D_DESC t = {UINT(w), UINT(h), 1, 1, DXGI_FORMAT_NV12, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_SHARED};
		ComPtr<ID3D11Texture2D> test;
		if (FAILED(main->CreateTexture2D(&t, nullptr, &test)) || !twin_of(test.Get()))
			own = nullptr;
	}
	/// La misma textura, vista desde el acceso propio.
	ComPtr<ID3D11Texture2D> twin_of(ID3D11Texture2D *t)
	{
		ComPtr<IDXGIResource> r;
		HANDLE handle = nullptr;
		ComPtr<ID3D11Texture2D> twin;
		if (FAILED(t->QueryInterface(IID_PPV_ARGS(&r))) || FAILED(r->GetSharedHandle(&handle)) || FAILED(own->OpenSharedResource(handle, IID_PPV_ARGS(&twin))))
			return nullptr;
		return twin;
	}
	bool open(const Str &codec, const json &s, Str &why)
	{
		apart();
		if (!session(codec, why))
			return false;
		bool hevc = codec == "hevc";
		static const std::map<Str, GUID> SPEED = {{"p1", NV_ENC_PRESET_P1_GUID}, {"p2", NV_ENC_PRESET_P2_GUID}, {"p3", NV_ENC_PRESET_P3_GUID}, {"p4", NV_ENC_PRESET_P4_GUID}, {"p5", NV_ENC_PRESET_P5_GUID}, {"p6", NV_ENC_PRESET_P6_GUID}, {"p7", NV_ENC_PRESET_P7_GUID}};
		auto speed = SPEED.find(text(s, "preset", "p4"));
		Str tune = text(s, "tune", "hq"), rc = text(s, "rate_control", "CBR"), profile = text(s, "profile"), passes = text(s, "multipass", "disabled");
		NV_ENC_TUNING_INFO tuning = tune == "ull" ? NV_ENC_TUNING_INFO_ULTRA_LOW_LATENCY : tune == "ll" ? NV_ENC_TUNING_INFO_LOW_LATENCY : NV_ENC_TUNING_INFO_HIGH_QUALITY;
		if (speed == SPEED.end())
			speed = SPEED.find("p4");
		NV_ENC_PRESET_CONFIG got = {};
		got.version = NV_ENC_PRESET_CONFIG_VER, got.presetCfg.version = NV_ENC_CONFIG_VER;
		if (!ok(nv->nvEncGetEncodePresetConfigEx(enc, guid_of(codec), speed->second, tuning, &got), "leer los ajustes", why))
			return false;
		NV_ENC_CONFIG &c = config;
		c = got.presetCfg;
		c.version = NV_ENC_CONFIG_VER;
		auto can = [&](NV_ENC_CAPS k) {
			NV_ENC_CAPS_PARAM p = {};
			int v = 0;
			p.version = NV_ENC_CAPS_PARAM_VER, p.capsToQuery = k;
			return nv->nvEncGetEncodeCaps(enc, guid_of(codec), &p, &v) == NV_ENC_SUCCESS ? v : 0;
		};
		double rate = double(fps) / den, key = num(s, "keyint_sec", 2);
		c.gopLength = uint32_t(std::max(1L, std::lround(key > 0 ? key * rate : rate * 4)));
		wait = std::clamp(whole(s, "bf", 2), 0, std::max(0, can(NV_ENC_CAPS_NUM_MAX_BFRAMES)));
		c.frameIntervalP = wait + 1;

		NV_ENC_RC_PARAMS &r = c.rcParams;
		if (rc == "CQP") {
			uint32_t q = uint32_t(std::clamp(whole(s, "cqp", 20), 0, 51));
			r.rateControlMode = NV_ENC_PARAMS_RC_CONSTQP, r.constQP = {q, q, q};
		} else {
			uint32_t avg = uint32_t(num(s, "bitrate", 6000) * 1000), top = uint32_t(num(s, "max_bitrate", 0) * 1000);
			r.rateControlMode = rc == "CBR" ? NV_ENC_PARAMS_RC_CBR : NV_ENC_PARAMS_RC_VBR;
			r.averageBitRate = avg, r.maxBitRate = rc == "CBR" ? avg : top ? top : avg / 2 * 3;
			r.vbvBufferSize = flag(s, "use_bufsize") ? uint32_t(num(s, "buffer_size", avg / 1000.) * 1000) : avg;
			r.vbvInitialDelay = 0;
			r.multiPass = passes == "qres" ? NV_ENC_TWO_PASS_QUARTER_RESOLUTION : passes == "fullres" ? NV_ENC_TWO_PASS_FULL_RESOLUTION : NV_ENC_MULTI_PASS_DISABLED;
		}
		r.enableAQ = flag(s, "adaptive_quantization", true), r.aqStrength = 8;
		r.enableLookahead = 0, r.lookaheadDepth = 0;

		// Color BT.709 de rango limitado, y los encabezados aparte.
		auto shared = [&](auto &x, auto &vui) {
			vui.videoSignalTypePresentFlag = vui.colourDescriptionPresentFlag = 1, vui.videoFormat = NV_ENC_VUI_VIDEO_FORMAT_UNSPECIFIED;
			vui.colourPrimaries = NV_ENC_VUI_COLOR_PRIMARIES_BT709, vui.transferCharacteristics = NV_ENC_VUI_TRANSFER_CHARACTERISTIC_BT709, vui.colourMatrix = NV_ENC_VUI_MATRIX_COEFFS_BT709;
			vui.bitstreamRestrictionFlag = 1;
			x.sliceMode = 3, x.sliceModeData = 1, x.disableSPSPPS = 1, x.repeatSPSPPS = 0, x.idrPeriod = c.gopLength, x.chromaFormatIDC = 1;
			x.outputPictureTimingSEI = 1;
		};
		if (hevc) {
			shared(c.encodeCodecConfig.hevcConfig, c.encodeCodecConfig.hevcConfig.hevcVUIParameters);
			c.profileGUID = NV_ENC_HEVC_PROFILE_MAIN_GUID;
		} else {
			shared(c.encodeCodecConfig.h264Config, c.encodeCodecConfig.h264Config.h264VUIParameters);
			c.profileGUID = profile == "baseline" ? NV_ENC_H264_PROFILE_BASELINE_GUID : profile == "main" ? NV_ENC_H264_PROFILE_MAIN_GUID : NV_ENC_H264_PROFILE_HIGH_GUID;
			if (profile == "baseline")
				c.frameIntervalP = 1, wait = 0;
		}
		NV_ENC_INITIALIZE_PARAMS &p = init;
		p = {};
		p.version = NV_ENC_INITIALIZE_PARAMS_VER;
		p.encodeGUID = guid_of(codec), p.presetGUID = speed->second, p.tuningInfo = tuning;
		p.encodeWidth = p.darWidth = p.maxEncodeWidth = uint32_t(w), p.encodeHeight = p.darHeight = p.maxEncodeHeight = uint32_t(h);
		p.frameRateNum = uint32_t(fps), p.frameRateDen = uint32_t(den);
		p.enablePTD = 1, p.encodeConfig = &c;
		if (!ok(nv->nvEncInitializeEncoder(enc, &p), "aceptar estas opciones", why))
			return false;
		ready = true;
		full = c.rcParams, flexible = rc != "CQP" && can(NV_ENC_CAPS_SUPPORT_DYN_BITRATE_CHANGE);
		note(Level::info, "NVENC: acceso a la tarjeta %s", own ? "propio" : "compartido con el motor");

		uint8_t head[1024];
		uint32_t size = 0;
		NV_ENC_SEQUENCE_PARAM_PAYLOAD q = {};
		q.version = NV_ENC_SEQUENCE_PARAM_PAYLOAD_VER;
		q.spsppsBuffer = head, q.inBufferSize = sizeof head, q.outSPSPPSPayloadSize = &size;
		if (!ok(nv->nvEncGetSequenceParams(enc, &q), "dar los encabezados", why))
			return false;
		extra.assign(head, head + size);
		// Cada espacio reserva unos 6 MB de RAM: los cuadros B que esperan al siguiente, y ese.
		// Con muchos fps no se espera a que cada cuadro termine, y eso pide otros tres.
		late = rate > 120 ? 3 : 0;
		slots.resize(size_t(wait + 1 + late));
		for (Slot &x : slots) {
			NV_ENC_CREATE_BITSTREAM_BUFFER b = {};
			b.version = NV_ENC_CREATE_BITSTREAM_BUFFER_VER;
			if (!ok(nv->nvEncCreateBitstreamBuffer(enc, &b), "reservar memoria", why))
				return false;
			x.output = b.bitstreamBuffer;
		}
		return true;
	}
	bool rate(double part) override
	{
		if (!flexible)
			return false;
		NV_ENC_RC_PARAMS &r = config.rcParams;
		r.averageBitRate = uint32_t(full.averageBitRate * part), r.maxBitRate = uint32_t(full.maxBitRate * part), r.vbvBufferSize = uint32_t(full.vbvBufferSize * part);
		NV_ENC_RECONFIGURE_PARAMS p = {};
		p.version = NV_ENC_RECONFIGURE_PARAMS_VER, p.reInitEncodeParams = init;
		Str why;
		if (ok(nv->nvEncReconfigureEncoder(enc, &p), "cambiar los kbps", why))
			return true;
		note(Level::warning, "NVENC: %s", why.c_str());
		return flexible = false;
	}
	bool encode(const AVFrame &f, int64_t index, bool key, std::vector<std::shared_ptr<AVPacket>> &out) override
	{
		Slot *s = nullptr;
		for (;;) {
			auto i = std::find_if(slots.begin(), slots.end(), [](const Slot &x) { return !x.input; });
			if (i != slots.end()) {
				s = &*i;
				break;
			}
			if (!done || !read(out))
				return false;
		}
		Str why;
		auto [it, fresh] = known.try_emplace({f.data[0], f.data[1]});
		if (fresh && own)
			it->second.twin = twin_of(reinterpret_cast<ID3D11Texture2D *>(f.data[0]));
		if (fresh) {
			NV_ENC_REGISTER_RESOURCE r = {};
			r.version = NV_ENC_REGISTER_RESOURCE_VER;
			r.resourceType = NV_ENC_INPUT_RESOURCE_TYPE_DIRECTX, r.resourceToRegister = own ? it->second.twin.Get() : reinterpret_cast<ID3D11Texture2D *>(f.data[0]), r.subResourceIndex = uint32_t(reinterpret_cast<intptr_t>(f.data[1]));
			r.width = uint32_t(w), r.height = uint32_t(h), r.bufferFormat = NV_ENC_BUFFER_FORMAT_NV12, r.bufferUsage = NV_ENC_INPUT_IMAGE;
			if (!ok(nv->nvEncRegisterResource(enc, &r), "tomar la imagen", why)) {
				known.erase(it);
				return note(Level::error, "NVENC: %s", why.c_str()), false;
			}
			it->second.id = r.registeredResource;
		}
		Known &image = it->second;
		// Con acceso propio, nadie más avisa que el dibujo de este cuadro todavía no termina.
		if (auto mark = uint64_t(uintptr_t(f.opaque)); own && mark)
			wait_drawn(mark);
		// Una imagen que se repite puede estar ya adentro: se toma una sola vez.
		if (!image.uses) {
			NV_ENC_MAP_INPUT_RESOURCE m = {};
			m.version = NV_ENC_MAP_INPUT_RESOURCE_VER, m.registeredResource = image.id;
			if (!ok(nv->nvEncMapInputResource(enc, &m), "leer la imagen", why))
				return note(Level::error, "NVENC: %s", why.c_str()), false;
			image.input = m.mappedResource, image.format = m.mappedBufferFmt;
		}
		image.uses++;
		s->input = &image;
		s->frame.reset(av_frame_clone(&f), [](AVFrame *x) { av_frame_free(&x); });
		NV_ENC_PIC_PARAMS p = {};
		p.version = NV_ENC_PIC_PARAMS_VER;
		p.inputBuffer = image.input, p.bufferFmt = image.format, p.outputBitstream = s->output;
		p.inputWidth = uint32_t(w), p.inputHeight = uint32_t(h), p.pictureStruct = NV_ENC_PIC_STRUCT_FRAME;
		p.inputTimeStamp = uint64_t(index), p.inputDuration = 1;
		p.encodePicFlags = key ? NV_ENC_PIC_FLAG_FORCEIDR : 0;
		NVENCSTATUS r = nv->nvEncEncodePicture(enc, &p);
		if (r != NV_ENC_SUCCESS && r != NV_ENC_ERR_NEED_MORE_INPUT) {
			ok(r, "comprimir", why);
			return note(Level::error, "NVENC: %s", why.c_str()), false;
		}
		// Cada paquete sale con la hora del cuadro que entró `wait` antes: así nunca pasa de la suya, aunque falten cuadros.
		if (order.empty() && newest < 0 && times.empty())
			for (int i = wait; i > 0; i--)
				times.push_back(index - i);
		order.push_back(index), times.push_back(index), busy.push_back(s);
		if (r == NV_ENC_SUCCESS)
			done = busy.size();
		while (done > size_t(late))
			if (!read(out))
				return false;
		return true;
	}

private:
	/// Una textura de la tarjeta que NVENC ya conoce.
	struct Known {
		ComPtr<ID3D11Texture2D> twin;
		NV_ENC_REGISTERED_PTR id = nullptr;
		NV_ENC_INPUT_PTR input = nullptr;
		NV_ENC_BUFFER_FORMAT format = NV_ENC_BUFFER_FORMAT_NV12;
		int uses = 0;
	};
	struct Slot {
		Known *input = nullptr;
		NV_ENC_OUTPUT_PTR output = nullptr;
		std::shared_ptr<AVFrame> frame; // no se reutiliza mientras se comprime
	};
	void free(Slot &s)
	{
		if (s.input && !--s.input->uses)
			nv->nvEncUnmapInputResource(enc, s.input->input);
		s.input = nullptr, s.frame.reset();
	}
	bool ok(NVENCSTATUS r, const char *what, Str &why)
	{
		if (r == NV_ENC_SUCCESS)
			return true;
		why = Str("la tarjeta no pudo ") + what + " (" + std::to_string(int(r)) + ")";
		return false;
	}
	/// Lee el más antiguo de los que ya están listos, esperando si aún se comprime.
	bool read(std::vector<std::shared_ptr<AVPacket>> &out)
	{
		Slot &s = *busy.front();
		NV_ENC_LOCK_BITSTREAM b = {};
		b.version = NV_ENC_LOCK_BITSTREAM_VER, b.outputBitstream = s.output;
		Str why;
		if (!ok(nv->nvEncLockBitstream(enc, &b), "entregar el video", why))
			return note(Level::error, "NVENC: %s", why.c_str()), false;
		std::shared_ptr<AVPacket> p(av_packet_alloc(), [](AVPacket *x) { av_packet_free(&x); });
		bool fits = av_new_packet(p.get(), int(b.bitstreamSizeInBytes)) >= 0;
		if (fits)
			memcpy(p->data, b.bitstreamBufferPtr, b.bitstreamSizeInBytes);
		int64_t turn = order.front();
		p->pts = int64_t(b.outputTimeStamp), p->dts = times.front(), newest = std::max(newest, p->pts);
		if (b.pictureType == NV_ENC_PIC_TYPE_IDR)
			p->flags |= AV_PKT_FLAG_KEY;
		nv->nvEncUnlockBitstream(enc, s.output);
		order.pop_front(), times.pop_front(), busy.pop_front(), done--;
		// La imagen que entró con este espacio puede ser de otro cuadro del mismo grupo: se sueltan cuando sale el grupo entero.
		used.push_back(&s);
		if (newest <= turn) {
			for (Slot *x : used)
				free(*x);
			used.clear();
		}
		if (fits)
			out.push_back(p);
		return fits;
	}
	const Api *nv = api();
	ComPtr<ID3D11Device> own;
	void *enc = nullptr;
	bool ready = false;
	std::vector<Slot> slots;
	std::deque<Slot *> busy; // los que entraron, en orden; los primeros `done` ya se pueden leer
	std::vector<Slot *> used;
	size_t done = 0;
	std::map<std::pair<void *, void *>, Known> known; // las texturas de la tarjeta y su número
	std::deque<int64_t> order, times; // cuadros que entraron y no salieron, y las horas para `dts`
	int64_t newest = -1;
	int wait = 0, late = 0;
	NV_ENC_CONFIG config = {};
	NV_ENC_INITIALIZE_PARAMS init = {}; // apunta a `config`
	NV_ENC_RC_PARAMS full = {}; // lo pedido, antes de bajar por el internet
	bool flexible = false;
};

}
int nvidia_has(const Str &codec, Str &why)
{
	if (!api())
		return -1;
	Nvenc e;
	return e.session(codec, why);
}
std::unique_ptr<Direct> open_nvidia(const Str &codec, int w, int h, int fps, int den, const json &settings, Str &why)
{
	auto e = std::make_unique<Nvenc>();
	e->w = w, e->h = h, e->fps = std::max(1, fps), e->den = std::max(1, den);
	return e->open(codec, settings, why) ? std::move(e) : nullptr;
}
#else
int nvidia_has(const Str &, Str &) { return -1; }
std::unique_ptr<Direct> open_nvidia(const Str &, int, int, int, int, const json &, Str &) { return nullptr; }
#endif
