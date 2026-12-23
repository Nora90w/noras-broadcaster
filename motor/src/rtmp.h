// Cliente RTMP y RTMPS propio, solo para publicar. La conexión y el cifrado los pone libcurl.
#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

class Rtmp {
public:
	explicit Rtmp(const std::atomic<bool> &stop) : stop(stop) {}
	~Rtmp() { close(); }
	Rtmp(const Rtmp &) = delete;
	/// Hay libcurl en este equipo. Sin ella, la app sigue con el envío de OBS.
	static bool available();
	/// Conecta y pide publicar. Vuelve cuando el servidor acepta; si no, deja el motivo en `error`.
	/// Con `publish` en falso solo comprueba que el servidor responda, sin iniciar nada en el canal.
	bool open(const std::string &url, const std::string &key, const std::string &fourcc, bool publish = true);
	/// Atiende al servidor cuando no hay nada que enviar.
	bool keep() { return pull(false) && parse(); }
	/// Una etiqueta FLV: 8 sonido, 9 video, 18 datos. Espera si la red va lenta.
	bool send(uint8_t type, uint32_t ms, const uint8_t *data, size_t size);
	void close();

	enum class Fault { none, address, connect, rejected, lost };
	Fault fault = Fault::none;
	std::string error;
	uint64_t bytes = 0;

private:
	struct Incoming {
		uint32_t size = 0, stream = 0, time = 0;
		uint8_t type = 0;
		bool extended = false;
		std::vector<uint8_t> body;
	};
	bool fail(Fault f, const std::string &why);
	bool wait(bool write, int ms);
	bool push(const uint8_t *p, size_t n);
	/// Lee lo que haya. Con `block`, espera hasta tener algo.
	bool pull(bool block);
	bool need(size_t n);
	bool parse();
	bool handle(uint8_t type, const std::vector<uint8_t> &b);
	void pack(uint8_t channel, uint8_t type, uint32_t stream, uint32_t ms, const uint8_t *data, size_t size);
	bool command(uint8_t channel, uint32_t stream, const std::vector<uint8_t> &body);
	template<typename F> bool until(F done, int seconds);

	const std::atomic<bool> &stop;
	void *curl = nullptr;
	intptr_t sock = -1;
	std::vector<uint8_t> in, out;
	size_t at = 0;
	std::map<uint32_t, Incoming> channels;
	uint32_t in_chunk = 128, window = 2500000, stream = 0;
	uint64_t received = 0, acked = 0;
	bool connected = false, published = false;
};
