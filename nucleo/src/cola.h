// Lo ya comprimido que espera su turno para salir. Una sola copia para todos los destinos que usan el mismo codificador.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

/// Archivo temporal con espacios de tamaño fijo que se vuelven a usar. Se borra solo, aunque el motor se cierre de golpe.
class Disk {
public:
	static constexpr size_t SLOT = 4 << 20;
	explicit Disk(const std::string &folder) : folder(folder) {}
	~Disk();
	int save(const std::vector<uint8_t> &data); // -1 si no se pudo
	bool load(int slot, std::vector<uint8_t> &data);
	void release(int slot);
	size_t used();

private:
	bool open();
	std::mutex lock;
	std::string folder;
	FILE *file = nullptr;
	bool broken = false;
	std::set<int> free;
	int slots = 0;
};

using Data = std::shared_ptr<const std::vector<uint8_t>>;

/// Varios paquetes seguidos. Vive en la RAM o en el disco.
struct Block {
	~Block();
	Data get();
	std::mutex lock;
	std::shared_ptr<std::vector<uint8_t>> ram;
	std::weak_ptr<const std::vector<uint8_t>> loaded; // leído del disco por algún destino
	std::shared_ptr<Disk> disk;
	int slot = -1;
	size_t size = 0;
};
struct Packet {
	std::shared_ptr<Block> block;
	size_t at = 0, size = 0;
	int64_t pts = 0, dts = 0; // microsegundos del sistema
	uint64_t came = 0;        // cuándo salió del codificador, en ns
	bool video = false, key = false;
};

class Queue {
public:
	/// Lo que pasa de esto va al disco.
	static constexpr size_t RAM = 64 << 20;
	explicit Queue(const std::string &folder);
	~Queue();
	struct Loose {
		std::vector<uint8_t> data;
		int64_t pts, dts;
		bool video, key;
		uint64_t came;
	};
	/// Cada destino lee a su ritmo desde `next`. Lo que todos leyeron se borra.
	struct Reader {
		uint64_t next = 0;
		/// Lo que este destino ya recibió y el que llena la cola todavía no: hace falta si aquel se va.
		std::deque<Loose> ahead;
	};
	/// Paquete que recibió el destino `r`. Llena la cola uno solo, porque cada uno los recibe en momentos distintos.
	void add(Reader &r, const uint8_t *data, size_t size, int64_t pts, int64_t dts, bool video, bool key, uint64_t now);
	/// `r` no recibe más: otro sigue llenando la cola.
	void resign(Reader &r);
	void join(Reader &r);
	void leave(Reader &r);
	/// El paquete que sigue, o false si todavía no hay.
	bool peek(const Reader &r, Packet &p);
	void advance(Reader &r);
	/// Salta al primer cuadro clave que llegó en `since` o después. Devuelve cuántos cuadros de video se saltó.
	int seek(Reader &r, uint64_t since);
	void wait(const Reader &r, int ms);
	size_t in_ram();
	size_t on_disk() { return disk->used(); }

private:
	void put(const uint8_t *data, size_t size, int64_t pts, int64_t dts, bool video, bool key, uint64_t now);
	void trim();
	void spill();
	std::mutex lock;
	std::condition_variable news, work;
	std::deque<Packet> packets;
	uint64_t first = 0;
	std::set<Reader *> readers;
	std::vector<Reader *> feeding; // el primero llena la cola
	int64_t last[2] = {INT64_MIN, INT64_MIN};
	std::shared_ptr<Block> open;
	std::deque<std::weak_ptr<Block>> blocks; // llenos y en la RAM
	std::deque<std::shared_ptr<Block>> full; // por guardar en el disco
	std::shared_ptr<Disk> disk;
	bool ending = false;
	std::thread writer;
};
