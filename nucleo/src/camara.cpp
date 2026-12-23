// Cámaras y capturadoras, con los lectores de FFmpeg: DirectShow en Windows y V4L2 en Linux.
// Se muestra siempre el último cuadro que llegó: nada queda en espera, así la cámara no se atrasa.
#include "remuestreo.h"
#include "sonido.h"
#include "video_de.h"
#include <algorithm>
extern "C" {
#include <libavdevice/avdevice.h>
#include <libavutil/parseutils.h>
}
#ifdef _WIN32
#include <dshow.h>
#include <dvdmedia.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
#else
#include <fcntl.h>
#include <filesystem>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace {
struct Mode {
	int w, h;
	double least, most; // cuadros por segundo
	Str format;
};
struct Device {
	Str id, name, path;
};
#ifdef _WIN32
const char *READER = "dshow", *KEY = "video_device_id";
Str narrow(const wchar_t *w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	Str s(size_t(std::max(1, n)), 0);
	WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	s.resize(s.size() - 1);
	return s;
}
/// Como los guarda OBS: «nombre:ruta», con # y : cambiados.
Str escape(const Str &s)
{
	Str o;
	for (char c : s)
		o += c == '#' ? "#22" : c == ':' ? "#3A" : Str(1, c);
	return o;
}
void each_device(const GUID &what, const std::function<bool(const Device &, IMoniker *)> &f)
{
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	ComPtr<ICreateDevEnum> maker;
	ComPtr<IEnumMoniker> all;
	if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&maker))) || maker->CreateClassEnumerator(what, &all, 0) != S_OK)
		return;
	ComPtr<IMoniker> m;
	while (all->Next(1, m.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
		ComPtr<IPropertyBag> bag;
		if (FAILED(m->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&bag))))
			continue;
		VARIANT name, path;
		VariantInit(&name), VariantInit(&path);
		if (SUCCEEDED(bag->Read(L"FriendlyName", &name, nullptr))) {
			bool has = SUCCEEDED(bag->Read(L"DevicePath", &path, nullptr));
			Str n = narrow(name.bstrVal), p = has ? narrow(path.bstrVal) : "";
			LPOLESTR moniker = nullptr;
			Str reader = "video=" + n;
			// El nombre largo distingue dos cámaras iguales.
			if (SUCCEEDED(m->GetDisplayName(nullptr, nullptr, &moniker)) && moniker) {
				reader = narrow(moniker);
				std::replace(reader.begin(), reader.end(), ':', '_');
				CoTaskMemFree(moniker);
			}
			bool stop = f({escape(n) + ":" + escape(p), n, reader}, m.Get());
			VariantClear(&name), VariantClear(&path);
			if (stop)
				return;
		}
	}
}
std::vector<Device> devices(const GUID &what)
{
	std::vector<Device> o;
	each_device(what, [&](const Device &d, IMoniker *) { return o.push_back(d), false; });
	return o;
}
std::vector<Device> cameras() { return devices(CLSID_VideoInputDeviceCategory); }
Str fourcc(const GUID &g)
{
	if (g == MEDIASUBTYPE_RGB24)
		return "RGB24";
	if (g == MEDIASUBTYPE_RGB32)
		return "RGB32";
	Str s(reinterpret_cast<const char *>(&g.Data1), 4);
	return std::all_of(s.begin(), s.end(), [](char c) { return c >= ' ' && c <= 'z'; }) ? s : "";
}
std::vector<Mode> modes(const Str &id)
{
	std::vector<Mode> o;
	each_device(CLSID_VideoInputDeviceCategory, [&](const Device &d, IMoniker *m) {
		if (d.id != id)
			return false;
		ComPtr<IBaseFilter> f;
		ComPtr<IEnumPins> pins;
		ComPtr<IPin> pin;
		if (FAILED(m->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&f))) || FAILED(f->EnumPins(&pins)))
			return true;
		while (pins->Next(1, pin.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
			ComPtr<IAMStreamConfig> c;
			int n = 0, size = 0;
			PIN_DIRECTION dir;
			if (FAILED(pin->QueryDirection(&dir)) || dir != PINDIR_OUTPUT || FAILED(pin.As(&c)) || FAILED(c->GetNumberOfCapabilities(&n, &size)) || size != sizeof(VIDEO_STREAM_CONFIG_CAPS))
				continue;
			for (int i = 0; i < n; i++) {
				AM_MEDIA_TYPE *t = nullptr;
				VIDEO_STREAM_CONFIG_CAPS caps;
				if (FAILED(c->GetStreamCaps(i, &t, reinterpret_cast<BYTE *>(&caps))) || !t)
					continue;
				BITMAPINFOHEADER *b = t->formattype == FORMAT_VideoInfo && t->pbFormat ? &reinterpret_cast<VIDEOINFOHEADER *>(t->pbFormat)->bmiHeader : t->formattype == FORMAT_VideoInfo2 && t->pbFormat ? &reinterpret_cast<VIDEOINFOHEADER2 *>(t->pbFormat)->bmiHeader : nullptr;
				if (b && b->biWidth > 0 && caps.MaxFrameInterval > 0 && caps.MinFrameInterval > 0)
					o.push_back({int(b->biWidth), std::abs(int(b->biHeight)), 1e7 / double(caps.MaxFrameInterval), 1e7 / double(caps.MinFrameInterval), fourcc(t->subtype)});
				CoTaskMemFree(t->pbFormat);
				if (t->pUnk)
					t->pUnk->Release();
				CoTaskMemFree(t);
			}
		}
		return true;
	});
	return o;
}
#else
const char *READER = "v4l2", *KEY = "device_id";
std::vector<Device> cameras()
{
	std::vector<Device> o;
	std::error_code e;
	for (auto &x : std::filesystem::directory_iterator("/dev", e)) {
		Str p = x.path().string();
		if (!p.starts_with("/dev/video"))
			continue;
		int f = open(p.c_str(), O_RDWR | O_NONBLOCK);
		v4l2_capability c = {};
		if (f >= 0 && ioctl(f, VIDIOC_QUERYCAP, &c) >= 0 && ((c.capabilities & V4L2_CAP_DEVICE_CAPS ? c.device_caps : c.capabilities) & V4L2_CAP_VIDEO_CAPTURE))
			o.push_back({p, reinterpret_cast<char *>(c.card), p});
		if (f >= 0)
			close(f);
	}
	std::sort(o.begin(), o.end(), [](auto &a, auto &b) { return a.path < b.path; });
	return o;
}
std::vector<Mode> modes(const Str &id)
{
	std::vector<Mode> o;
	int f = open(id.c_str(), O_RDWR | O_NONBLOCK);
	if (f < 0)
		return o;
	v4l2_fmtdesc d = {};
	for (d.type = V4L2_BUF_TYPE_VIDEO_CAPTURE; ioctl(f, VIDIOC_ENUM_FMT, &d) >= 0; d.index++) {
		v4l2_frmsizeenum s = {};
		for (s.pixel_format = d.pixelformat; ioctl(f, VIDIOC_ENUM_FRAMESIZES, &s) >= 0; s.index++) {
			if (s.type != V4L2_FRMSIZE_TYPE_DISCRETE)
				break;
			v4l2_frmivalenum i = {};
			double least = 1000, most = 0;
			for (i.pixel_format = d.pixelformat, i.width = s.discrete.width, i.height = s.discrete.height; ioctl(f, VIDIOC_ENUM_FRAMEINTERVALS, &i) >= 0 && i.type == V4L2_FRMIVAL_TYPE_DISCRETE; i.index++) {
				double r = double(i.discrete.denominator) / std::max(1u, i.discrete.numerator);
				least = std::min(least, r), most = std::max(most, r);
			}
			o.push_back({int(s.discrete.width), int(s.discrete.height), least, most, Str(reinterpret_cast<char *>(&d.pixelformat), 4)});
		}
	}
	close(f);
	return o;
}
#endif

class Camera : public Source {
	std::thread thread;
	std::atomic<bool> quit{false}, visible{false};
	bool off = false;
	std::mutex lock;
	Frame fresh;
	Loader loader;
	Shot shot;
	void update() override
	{
		stop();
		off = !flag(settings, "active", true);
		if (visible || !flag(settings, "deactivate_when_not_showing"))
			start();
	}
	void start()
	{
		if (off || thread.joinable())
			return;
		quit = false;
		thread = std::thread([this, s = settings] { run(s); });
	}
	void stop()
	{
		quit = true;
		if (thread.joinable())
			thread.join();
		fresh = nullptr, shot = {};
	}
	void shown(bool on) override
	{
		visible = on;
		if (flag(settings, "deactivate_when_not_showing"))
			on ? start() : stop();
	}
	void press(const Str &key) override
	{
		if (key != "activate")
			return;
		off = !off;
		off ? stop() : start();
	}
	Shot shoot(uint64_t) override
	{
		Frame f;
		{
			std::lock_guard<std::mutex> l(lock);
			std::swap(f, fresh);
		}
		if (f) {
			shot = loader.load(f, text(settings, "color_space"), text(settings, "color_range"));
			if (shot && flag(settings, "flip_vertically")) {
				if (!turned || turned->w != f->width || turned->h != f->height)
					turned = gpu().create(f->width, f->height, Format::bgra, true);
				gpu().target(*turned);
				paint(*shot.tex, Quad::rect(0, 0, float(f->width), float(f->height), 0, 1, 1, 0), Blend::none, Scaling::point, 1, true);
				shot = {turned, true};
			}
			w = f->width, h = f->height, shot.mark = new_mark();
		}
		return shot;
	}
	Tex turned;
	void run(const json s)
	{
		name_thread("nora-camara");
		bool told = false;
		while (!quit) {
			if (once(s, told))
				told = false;
			else if (!told && !text(s, KEY).empty()) {
				told = true;
				event("aviso", {{"fuente", id}, {"texto", "No pude abrir la cámara «" + name + "». Puede que otro programa la esté usando. Sigo intentando."}});
			}
			for (int i = 0; i < 20 && !quit; i++)
				sleep_ms(100);
		}
	}
	/// Lee hasta que se desconecte. Falso si no se pudo abrir.
	bool once(const json &s, bool quiet)
	{
		Str want = text(s, KEY), url;
		for (const Device &d : cameras())
			if (d.id == want || (url.empty() && want.empty()))
				url = d.path;
#ifdef _WIN32
		if (url.empty()) {
			// Cambió de puerto USB: vale la que se llame igual.
			Str only = want.substr(0, want.find(':'));
			for (const Device &d : cameras())
				if (escape(d.name) == only)
					url = d.path;
		}
		if (!url.empty() && !url.starts_with("video="))
			url = "video=" + url;
		if (Str a = text(s, "audio_device_id"); flag(s, "use_custom_audio_device") && !a.empty())
			for (const Device &d : devices(CLSID_AudioInputDeviceCategory))
				if (d.id == a)
					url += ":audio=" + d.path;
#endif
		if (url.empty())
			return false;
		AVFormatContext *f = avformat_alloc_context();
		f->interrupt_callback = {[](void *p) { return int(static_cast<Camera *>(p)->quit); }, this};
		f->flags |= AVFMT_FLAG_NOBUFFER;
		AVDictionary *o = nullptr;
		pick(s, want, &o);
		avdevice_register_all();
		int r = avformat_open_input(&f, url.c_str(), av_find_input_format(READER), &o);
		av_dict_free(&o);
		if (r < 0) {
			char why[128];
			av_strerror(r, why, sizeof why);
			if (!quiet)
				note(Level::warning, "Cámara %s: %s", name.c_str(), why);
			return false;
		}
		struct Stream {
			AVCodecContext *x = nullptr;
			~Stream() { avcodec_free_context(&x); }
		};
		std::vector<Stream> in(f->nb_streams);
		for (unsigned i = 0; i < f->nb_streams; i++) {
			const AVCodec *c = avcodec_find_decoder(f->streams[i]->codecpar->codec_id);
			if (!c)
				continue;
			in[i].x = avcodec_alloc_context3(c);
			avcodec_parameters_to_context(in[i].x, f->streams[i]->codecpar);
			in[i].x->flags |= AV_CODEC_FLAG_LOW_DELAY, in[i].x->thread_count = 1;
			if (avcodec_open2(in[i].x, c, nullptr) < 0)
				avcodec_free_context(&in[i].x);
		}
		AVPacket *p = av_packet_alloc();
		SwrContext *swr = nullptr;
		Loader convert;
		std::vector<float> out;
		while (!quit) {
			r = av_read_frame(f, p);
			if (r == AVERROR(EAGAIN)) {
				sleep_ms(2);
				continue;
			}
			if (r < 0)
				break;
			AVCodecContext *x = in[size_t(p->stream_index)].x;
			if (x && avcodec_send_packet(x, p) >= 0) {
				Frame d = new_frame();
				while (avcodec_receive_frame(x, d.get()) >= 0) {
					if (x->codec_type == AVMEDIA_TYPE_VIDEO) {
						Frame ready = convert.ready(d);
						std::lock_guard<std::mutex> l(lock);
						fresh = ready;
					} else if (line) {
						if (!swr && !(swr = to_stereo(d->ch_layout, AVSampleFormat(d->format), d->sample_rate, RATE)))
							break;
						out.resize(size_t(swr_get_out_samples(swr, d->nb_samples)) * 2);
						uint8_t *q[] = {reinterpret_cast<uint8_t *>(out.data())};
						int n = swr_convert(swr, q, int(out.size() / 2), const_cast<const uint8_t **>(d->extended_data), d->nb_samples);
						if (n > 0)
							line->write(out.data(), n, now_ns() - uint64_t(n) * SEC / RATE);
					}
					d = new_frame();
				}
			}
			av_packet_unref(p);
		}
		av_packet_free(&p);
		swr_free(&swr);
		avformat_close_input(&f);
		return true;
	}
	/// DirectShow compara intervalos exactos: 30,00003 no vale en una cámara de 30. Busca cómo escribirlo para que FFmpeg llegue al mismo intervalo.
	static Str spell(double rate)
	{
		int64_t want = std::llround(1e7 / rate);
		for (double x : {std::round(rate), rate, 1e7 / (double(want) + 0.5), 1e7 / (double(want) + 0.25), 1e7 / (double(want) + 0.75)}) {
			Str s = std::to_string(x);
			AVRational q;
			if (av_parse_video_rate(&q, s.c_str()) >= 0 && q.num > 0 && int64_t(q.den) * 10000000 / q.num == want)
				return s;
		}
		return std::to_string(rate);
	}
	/// Elige tamaño, cuadros por segundo y formato entre los que la cámara ofrece.
	void pick(const json &s, const Str &device, AVDictionary **o)
	{
		int W = 0, H = 0;
		double rate = 0;
#ifdef _WIN32
		av_dict_set(o, "rtbufsize", "100000000", 0);
		if (whole(s, "res_type") == 1) {
			sscanf(text(s, "resolution").c_str(), "%dx%d", &W, &H);
			double i = num(s, "frame_interval", -1);
			rate = i > 0 ? 1e7 / i : world.rate();
		}
#else
		int64_t size = int64_t(num(s, "resolution", -1)), fr = int64_t(num(s, "framerate", -1));
		if (size > 0)
			W = int(size >> 16 & 0xFFFF), H = int(size & 0xFFFF);
		if (fr > 0 && (fr >> 32))
			rate = double(fr & 0xFFFFFFFF) / double(fr >> 32);
#endif
		auto all = modes(device);
		if (all.empty())
			return;
		if (!W) {
			// De fábrica: lo más grande que llegue a 30 cuadros, sin pasar de 1080p.
			for (const Mode &m : all)
				if (m.most >= 29 && m.h <= 1080 && m.w * m.h > W * H)
					W = m.w, H = m.h;
			if (!W)
				W = all[0].w, H = all[0].h;
		}
		const Mode *best = nullptr;
		auto score = [&](const Mode &m) {
			// Entre formatos iguales, el que no hay que descomprimir gasta menos procesador.
			return std::min(m.most, rate > 0 ? rate : 60) * 10 + (m.format == "NV12" ? 3 : m.format == "YUY2" || m.format == "YUYV" ? 2 : m.format == "MJPG" ? 1 : 0);
		};
		for (const Mode &m : all)
			if (m.w == W && m.h == H && (!best || score(m) > score(*best)))
				best = &m;
		if (!best)
			return;
		if (rate <= 0)
			rate = std::min(best->most, 60.0);
		av_dict_set(o, "video_size", (std::to_string(W) + "x" + std::to_string(H)).c_str(), 0);
		av_dict_set(o, "framerate", spell(std::clamp(rate, best->least, best->most)).c_str(), 0);
#ifdef _WIN32
		if (best->format == "MJPG")
			av_dict_set(o, "vcodec", "mjpeg", 0);
		else if (best->format == "H264")
			av_dict_set(o, "vcodec", "h264", 0);
		else if (best->format == "NV12" || best->format == "YUY2")
			av_dict_set(o, "pixel_format", best->format == "NV12" ? "nv12" : "yuyv422", 0);
#else
		if (best->format == "MJPG")
			av_dict_set(o, "input_format", "mjpeg", 0);
		else if (best->format == "NV12" || best->format == "YUYV")
			av_dict_set(o, "input_format", best->format == "NV12" ? "nv12" : "yuyv422", 0);
#endif
	}

public:
	~Camera() override { stop(); }
	bool stopped() const { return off; }
};
json device_options()
{
	json o = json::array();
	for (const Device &d : cameras())
		o.push_back(form::option(d.name, d.id));
	return o;
}
json fields(const json &s, Source *from)
{
	json f = json::array({form::choice(KEY, "Dispositivo", device_options())});
	auto all = modes(text(s, KEY));
	json sizes = json::array(), rates = json::array();
	std::set<std::pair<int, int>> seen;
	double top = 0;
	for (const Mode &m : all)
		seen.insert({-m.w * m.h, m.w}), top = std::max(top, m.most);
#ifdef _WIN32
	auto *c = static_cast<Camera *>(from);
	f.push_back(form::button("activate", c && c->stopped() ? "Activar" : "Desactivar"));
	f.push_back(form::toggle("deactivate_when_not_showing", "Desactivar cuando no se muestre"));
	f.push_back(form::choice("res_type", "Tipo de resolución/FPS", json::array({form::option("Dispositivo predeterminado", 0), form::option("Personalizado", 1)}), "entero"));
	if (whole(s, "res_type") == 1) {
		for (auto &[area, w] : seen)
			sizes.push_back(form::option(std::to_string(w) + "x" + std::to_string(-area / w), std::to_string(w) + "x" + std::to_string(-area / w)));
		rates.push_back(form::option("Emparejar con los FPS de salida", -1));
		for (int r : {120, 60, 50, 30, 25, 24, 20, 15, 10, 5})
			if (r <= top + 0.5)
				rates.push_back(form::option(std::to_string(r), 10000000 / r));
		f.push_back(form::choice("resolution", "Resolución", sizes, "texto", true));
		f.push_back(form::choice("frame_interval", "FPS", rates, "entero"));
	}
	f.push_back(form::choice("color_space", "Espacio de color", json::array({form::option("Por defecto", "default"), form::option("Rec. 709", "709"), form::option("Rec. 601", "601")})));
	f.push_back(form::choice("color_range", "Rango de colores", json::array({form::option("Predeterminado", "default"), form::option("Limitado", "partial"), form::option("Completo", "full")})));
	f.push_back(form::toggle("flip_vertically", "Voltear verticalmente"));
	f.push_back(form::toggle("use_custom_audio_device", "Utilizar dispositivo de audio personalizado"));
	if (flag(s, "use_custom_audio_device")) {
		json o = json::array();
		for (const Device &d : devices(CLSID_AudioInputDeviceCategory))
			o.push_back(form::option(d.name, d.id));
		f.push_back(form::choice("audio_device_id", "Dispositivo de audio", o));
	}
#else
	(void)from;
	sizes.push_back(form::option("Dejar sin cambios", -1)), rates.push_back(form::option("Dejar sin cambios", -1));
	for (auto &[area, w] : seen)
		sizes.push_back(form::option(std::to_string(w) + "x" + std::to_string(-area / w), int64_t(w) << 16 | -area / w));
	for (int r : {120, 60, 50, 30, 25, 24, 20, 15, 10, 5})
		if (r <= top + 0.5)
			rates.push_back(form::option(std::to_string(r), int64_t(1) << 32 | r));
	f.push_back(form::choice("resolution", "Resolución", sizes, "entero"));
	f.push_back(form::choice("framerate", "Velocidad de cuadros", rates, "entero"));
	f.push_back(form::choice("color_range", "Rango de color", json::array({form::option("Predeterminado", 0), form::option("Limitado", 1), form::option("Completo", 2)}), "entero"));
#endif
	return f;
}
#ifdef _WIN32
Register camera({"dshow_input", "dshow_input", "Dispositivo de captura de video", true, true, false, {{"frame_interval", -1}, {"res_type", 0}, {"video_format", 0}, {"active", true}, {"color_space", "default"}, {"color_range", "default"}, {"audio_output_mode", 0}, {"autorotation", true}, {"hw_decode", false}}, fields, maker<Camera>()});
#else
Register camera({"v4l2_input", "v4l2_input", "Dispositivo de captura de video (V4L2)", true, false, false, {{"resolution", -1}, {"framerate", -1}, {"color_range", 0}, {"buffering", true}}, fields, maker<Camera>()});
#endif
}
