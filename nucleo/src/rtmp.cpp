#include "rtmp.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <curl/curl.h>
#include <filesystem>
#include <random>
#include "biblioteca.h"
#ifdef _WIN32
#include <winsock2.h>
#define poll WSAPoll
#else
#include <poll.h>
#endif

// libcurl se abre al usarla: si falta, se avisa al empezar a transmitir.
#define FUNCS(X) X(curl_global_init) X(curl_easy_init) X(curl_easy_setopt) X(curl_easy_perform) X(curl_easy_getinfo) X(curl_easy_send) X(curl_easy_recv) X(curl_easy_cleanup) X(curl_easy_strerror)
#undef curl_easy_setopt
#undef curl_easy_getinfo
struct Curl {
#define X(n) decltype(&::n) n = nullptr;
	FUNCS(X)
#undef X
	bool ok = false;
	Curl()
	{
		void *lib = nullptr;
		for (const char *n : {"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.dll", "libcurl"})
			if (!lib)
				lib = open_library(n);
		if (!lib)
			return;
		ok = true;
#define X(n) ok = (n = reinterpret_cast<decltype(n)>(symbol(lib, #n))) && ok;
		FUNCS(X)
#undef X
		ok = ok && c_init();
	}
	bool c_init() { return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK; }
};
static Curl &c()
{
	static Curl one;
	return one;
}
bool Rtmp::available() { return c().ok; }

static constexpr uint32_t OUT_CHUNK = 4096;
static constexpr int PATIENCE = 10; // segundos sin avanzar antes de dar la conexión por perdida
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<uint8_t>;

// ---- AMF0, lo justo para las órdenes
static void be(Bytes &b, uint64_t v, int n)
{
	while (n--)
		b.push_back(uint8_t(v >> (8 * n)));
}
static uint32_t be(const uint8_t *p, int n)
{
	uint32_t v = 0;
	while (n--)
		v = v << 8 | *p++;
	return v;
}
static void raw(Bytes &b, std::string_view s)
{
	be(b, s.size(), 2);
	b.insert(b.end(), s.begin(), s.end());
}
static void str(Bytes &b, std::string_view s)
{
	b.push_back(2);
	raw(b, s);
}
static void number(Bytes &b, double v)
{
	uint64_t u;
	memcpy(&u, &v, 8);
	b.push_back(0);
	be(b, u, 8);
}
static void field(Bytes &b, std::string_view k, std::string_view v)
{
	raw(b, k);
	str(b, v);
}
static Bytes order(std::string_view name, double id)
{
	Bytes b;
	str(b, name);
	number(b, id);
	return b;
}
/// Primer texto que sigue a la clave `k` en un objeto AMF0.
static std::string find(const Bytes &b, std::string_view k)
{
	std::string_view s(reinterpret_cast<const char *>(b.data()), b.size());
	size_t i = s.find(k);
	if (i == s.npos || (i += k.size()) + 3 > s.size() || s[i] != 2)
		return "";
	return std::string(s.substr(i + 3, be(b.data() + i + 1, 2)));
}

bool Rtmp::fail(Fault f, const std::string &why)
{
	if (fault == Fault::none) {
		fault = f;
		error = why;
	}
	return false;
}
bool Rtmp::wait(bool write, int ms)
{
	pollfd p = {};
	p.fd = sock;
	p.events = short(write ? POLLOUT : POLLIN);
	return poll(&p, 1, ms) > 0;
}
bool Rtmp::push(const uint8_t *p, size_t n)
{
	auto limit = Clock::now() + std::chrono::seconds(PATIENCE);
	while (n) {
		size_t sent = 0;
		CURLcode r = c().curl_easy_send(curl, p, n, &sent);
		if (r == CURLE_OK && sent) {
			p += sent, n -= sent, bytes += sent;
			limit = Clock::now() + std::chrono::seconds(PATIENCE);
		} else if (r != CURLE_AGAIN && r != CURLE_OK)
			return fail(Fault::lost, c().curl_easy_strerror(r));
		else {
			if (stop)
				return fail(Fault::lost, "");
			if (Clock::now() > limit)
				return fail(Fault::lost, "La red no avanza.");
			wait(true, 100);
		}
	}
	return true;
}
bool Rtmp::pull(bool block)
{
	auto limit = Clock::now() + std::chrono::seconds(PATIENCE);
	if (at) {
		in.erase(in.begin(), in.begin() + at);
		at = 0;
	}
	uint8_t b[8192];
	for (bool any = false;;) {
		size_t n = 0;
		CURLcode r = c().curl_easy_recv(curl, b, sizeof b, &n);
		if (r == CURLE_OK && n) {
			in.insert(in.end(), b, b + n);
			received += n;
			any = true;
		} else if (r == CURLE_OK)
			// Aceptó la app y colgó al oír la clave: eso es un rechazo.
			return fail(connected && !published ? Fault::rejected : Fault::lost, "El servidor cerró la conexión.");
		else if (r != CURLE_AGAIN)
			return fail(Fault::lost, c().curl_easy_strerror(r));
		else {
			if (any || !block)
				return true;
			if (stop)
				return fail(Fault::lost, "");
			if (Clock::now() > limit)
				return fail(Fault::lost, "El servidor no responde.");
			wait(false, 100);
		}
	}
}
bool Rtmp::need(size_t n)
{
	while (in.size() - at < n)
		if (!pull(true))
			return false;
	return true;
}

void Rtmp::pack(uint8_t channel, uint8_t type, uint32_t id, uint32_t ms, const uint8_t *data, size_t size)
{
	bool ext = ms >= 0xFFFFFF;
	out.push_back(channel);
	be(out, ext ? 0xFFFFFF : ms, 3);
	be(out, size, 3);
	out.push_back(type);
	for (int i = 0; i < 4; i++)
		out.push_back(uint8_t(id >> (8 * i)));
	if (ext)
		be(out, ms, 4);
	for (size_t i = 0; i < size; i += OUT_CHUNK) {
		if (i) {
			out.push_back(0xC0 | channel);
			if (ext)
				be(out, ms, 4);
		}
		out.insert(out.end(), data + i, data + i + std::min<size_t>(OUT_CHUNK, size - i));
	}
}
bool Rtmp::command(uint8_t channel, uint32_t id, const Bytes &body)
{
	out.clear();
	pack(channel, 20, id, 0, body.data(), body.size());
	return push(out.data(), out.size());
}

/// Atiende los mensajes completos que ya llegaron.
bool Rtmp::parse()
{
	for (;;) {
		const uint8_t *p = in.data() + at;
		size_t have = in.size() - at, n = 1;
		if (!have)
			break;
		uint32_t id = p[0] & 63;
		n += id == 0 ? 1 : id == 1 ? 2 : 0;
		if (have < n)
			break;
		if (id < 2)
			id = 64 + p[1] + (id ? p[2] * 256 : 0);
		static const int HEAD[] = {11, 7, 3, 0};
		int kind = p[0] >> 6, head = HEAD[kind];
		if (have < n + head)
			break;
		Incoming m = channels[id]; // copia: solo se guarda si el trozo está entero
		const uint8_t *h = p + n;
		n += head;
		if (kind < 3)
			m.extended = (m.time = be(h, 3)) == 0xFFFFFF;
		if (kind < 2) {
			m.size = be(h + 3, 3);
			m.type = h[6];
		}
		if (m.extended)
			n += 4;
		if (m.size > 8 << 20)
			return fail(Fault::lost, "El servidor respondió algo que no entiendo.");
		size_t part = std::min<size_t>(in_chunk, m.size - m.body.size());
		if (have < n + part)
			break;
		m.body.insert(m.body.end(), p + n, p + n + part);
		at += n + part;
		if (m.body.size() < m.size) {
			channels[id] = std::move(m);
			continue;
		}
		Bytes body = std::move(m.body);
		m.body.clear();
		channels[id] = m;
		if (!handle(m.type, body))
			return false;
	}
	if (received - acked >= window / 2) {
		acked = received;
		Bytes b;
		be(b, uint32_t(received), 4);
		out.clear();
		pack(2, 3, 0, 0, b.data(), b.size());
		return push(out.data(), out.size());
	}
	return true;
}
bool Rtmp::handle(uint8_t type, const Bytes &b)
{
	if (type == 1 && b.size() >= 4)
		in_chunk = std::max(1u, be(b.data(), 4) & 0x7FFFFFFF);
	else if (type == 5 && b.size() >= 4)
		window = std::max(1000u, be(b.data(), 4));
	else if (type == 4 && b.size() >= 6 && be(b.data(), 2) == 6) {
		// El servidor pregunta si seguimos aquí. Sin respuesta, corta.
		Bytes r = b;
		r[1] = 7;
		out.clear();
		pack(2, 4, 0, 0, r.data(), r.size());
		return push(out.data(), out.size());
	} else if ((type == 20 || type == 17) && b.size() > 12) {
		Bytes m(b.begin() + (type == 17), b.end());
		std::string name = m[0] == 2 ? std::string(m.begin() + 3, m.begin() + std::min<size_t>(m.size(), 3 + be(m.data() + 1, 2))) : "";
		size_t i = 3 + name.size();
		double id = 0;
		if (m.size() >= i + 9) {
			uint64_t u = uint64_t(be(m.data() + i + 1, 4)) << 32 | be(m.data() + i + 5, 4);
			memcpy(&id, &u, 8);
		}
		std::string code = find(m, "code"), why = find(m, "description");
		if (name == "_result" && id == 1)
			connected = true;
		else if (name == "_result" && id == 4 && m.size() >= i + 19) {
			uint64_t u = uint64_t(be(m.data() + i + 11, 4)) << 32 | be(m.data() + i + 15, 4);
			double v;
			memcpy(&v, &u, 8);
			stream = v > 0 && v < 1e9 ? uint32_t(v) : 1;
		} else if (name == "_error" && (id == 1 || id == 4))
			return fail(Fault::rejected, why.empty() ? code : why);
		else if (name == "onStatus" && code == "NetStream.Publish.Start")
			published = true;
		else if (name == "onStatus" && (find(m, "level") == "error" || code.find("Unpublish") != code.npos || code.find("Reject") != code.npos))
			return fail(published ? Fault::lost : Fault::rejected, why.empty() ? code : why);
		else if (name == "close")
			return fail(published ? Fault::lost : Fault::rejected, "El servidor cerró la conexión.");
	}
	return true;
}
template<typename F> bool Rtmp::until(F done, int seconds)
{
	auto limit = Clock::now() + std::chrono::seconds(seconds);
	while (!done()) {
		if (Clock::now() > limit)
			return fail(Fault::rejected, "El servidor no aceptó la transmisión.");
		if (!parse())
			return false;
		if (!done() && !pull(true))
			return false;
	}
	return true;
}

bool Rtmp::open(const std::string &address, const std::string &key, const std::string &fourcc, bool publish)
{
	// rtmps://servidor[:puerto]/app[/instancia]
	size_t i = address.find("://"), j = i == address.npos ? i : address.find('/', i + 3);
	bool tls = address.rfind("rtmps", 0) == 0;
	if (j == address.npos || j == i + 3)
		return fail(Fault::address, "");
	std::string host = address.substr(i + 3, j - i - 3), app = address.substr(j + 1), url = address;
	while (!app.empty() && app.back() == '/')
		app.pop_back();
	while (!url.empty() && url.back() == '/')
		url.pop_back();
	if (host.find(':', host.rfind(']') == host.npos ? 0 : host.rfind(']')) == host.npos)
		host += tls ? ":443" : ":1935";

    // Evita llamar a libcurl con un handle nulo y no ignora opciones rechazadas.
    if (!c().ok)
        return fail(Fault::connect, "No se pudo cargar o inicializar libcurl.");
    curl = c().curl_easy_init();
    if (!curl)
        return fail(Fault::connect, "libcurl no pudo crear la conexión.");
    auto set = c().curl_easy_setopt;
    auto option = [&](CURLoption name, auto value) {
        CURLcode r = set(curl, name, value);
        if (r == CURLE_OK)
            return true;
        return fail(Fault::connect, "libcurl rechazó la opción " + std::to_string(static_cast<int>(name)) + ": " + c().curl_easy_strerror(r));
    };
    std::string connect_url = (tls ? "https://" : "http://") + host;
    if (!option(CURLOPT_URL, connect_url.c_str()) || !option(CURLOPT_CONNECT_ONLY, 1L) || !option(CURLOPT_NOSIGNAL, 1L) || !option(CURLOPT_PROXY, "") || !option(CURLOPT_SSL_ENABLE_ALPN, 0L) || !option(CURLOPT_CONNECTTIMEOUT, long(PATIENCE)) || !option(CURLOPT_NOPROGRESS, 0L) || !option(CURLOPT_XFERINFODATA, &stop) || !option(CURLOPT_XFERINFOFUNCTION, +[](void *p, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int { return *static_cast<const std::atomic<bool> *>(p); }))
        return false;
    // La libcurl de MinGW busca su certificado CA en una ruta de MSYS2 que no existe en
    // Windows normales (error 77). El almacén de Windows lo tiene cualquier equipo, y el
    // cacert.pem junto al motor cubre los Windows que lo tengan vacío o capado.
    if (!option(CURLOPT_SSL_OPTIONS, long(CURLSSLOPT_NATIVE_CA)))
        return false;
#ifdef _WIN32
    wchar_t self[MAX_PATH] = L"";
    std::string ca;
    if (GetModuleFileNameW(nullptr, self, MAX_PATH)) {
        std::error_code ec;
        std::filesystem::path pem = std::filesystem::path(self).parent_path() / L"cacert.pem";
        if (std::filesystem::exists(pem, ec)) {
            auto u8 = pem.u8string();
            ca.assign(u8.begin(), u8.end());
            if (!option(CURLOPT_CAINFO, ca.c_str()))
                return false;
        }
    }
#endif
    if (CURLcode r = c().curl_easy_perform(curl); r != CURLE_OK)
        return fail(Fault::connect, "libcurl no pudo abrir la conexión (" + std::to_string(static_cast<int>(r)) + "): " + c().curl_easy_strerror(r));
    curl_socket_t s = CURL_SOCKET_BAD;
    if (CURLcode r = c().curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &s); r != CURLE_OK)
        return fail(Fault::connect, "libcurl no pudo obtener el socket (" + std::to_string(static_cast<int>(r)) + "): " + c().curl_easy_strerror(r));
    if (s == CURL_SOCKET_BAD)
        return fail(Fault::connect, "libcurl no entregó un socket de red válido.");
    sock = intptr_t(s);

	Bytes hello(1537);
	hello[0] = 3;
	std::mt19937 dice(std::random_device{}());
	for (size_t k = 9; k < hello.size(); k++)
		hello[k] = uint8_t(dice());
	if (!push(hello.data(), hello.size()) || !need(3073))
		return false;
	Bytes echo(in.begin() + 1, in.begin() + 1537);
	at = 3073;
	if (!push(echo.data(), echo.size()))
		return false;

	out.clear();
	Bytes size;
	be(size, OUT_CHUNK, 4);
	pack(2, 1, 0, 0, size.data(), 4);
	Bytes b = order("connect", 1);
	b.push_back(3);
	field(b, "app", app);
	field(b, "type", "nonprivate");
	field(b, "flashVer", "FMLE/3.0 (compatible; NoraBroadcaster)");
	field(b, "swfUrl", url);
	field(b, "tcUrl", url);
	if (!fourcc.empty()) {
		raw(b, "fourCcList");
		b.push_back(10);
		be(b, 1, 4);
		str(b, fourcc);
	}
	be(b, 9, 3);
	pack(3, 20, 0, 0, b.data(), b.size());
	if (!push(out.data(), out.size()) || !until([&] { return connected; }, PATIENCE))
		return false;
	if (!publish)
		return true;

	Bytes r = order("releaseStream", 2), f = order("FCPublish", 3), n = order("createStream", 4), p = order("publish", 5);
	for (Bytes *x : {&r, &f, &p}) {
		x->push_back(5);
		str(*x, key);
	}
	n.push_back(5);
	str(p, "live");
	return command(3, 0, r) && command(3, 0, f) && command(3, 0, n) && until([&] { return stream != 0; }, PATIENCE) && command(8, stream, p) && until([&] { return published; }, PATIENCE);
}
bool Rtmp::send(uint8_t type, uint32_t ms, const uint8_t *data, size_t size)
{
	// Lo que diga el servidor se atiende entre un envío y otro.
	if (!keep())
		return false;
	out.clear();
	pack(type == 8 ? 4 : type == 9 ? 6 : 5, type, stream, ms, data, size);
	return push(out.data(), out.size());
}
void Rtmp::close()
{
	if (!curl)
		return;
	if (published && fault == Fault::none) {
		Bytes d = order("deleteStream", 6);
		d.push_back(5);
		number(d, stream);
		command(3, 0, d);
	}
	c().curl_easy_cleanup(curl);
	curl = nullptr;
}
