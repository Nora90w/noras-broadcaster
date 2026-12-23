#include "cola.h"
#include <algorithm>
#include <chrono>
#include <util/platform.h>
#include <util/bmem.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#define fseeko _fseeki64
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

// ---- Disco
bool Disk::open()
{
	if (file || broken)
		return file;
	static std::atomic<int> n{0};
	std::string path = folder + "/retraso-" + std::to_string(getpid()) + "-" + std::to_string(n++) + ".tmp";
#ifdef _WIN32
	// D: Windows lo borra al cerrarse. T: evita escribir de más.
	wchar_t *w = nullptr;
	os_utf8_to_wcs_ptr(path.c_str(), 0, &w);
	file = _wfopen(w, L"w+bTD");
	bfree(w);
#else
	mode_t old = umask(077);
	file = fopen(path.c_str(), "w+b");
	umask(old);
	if (file)
		unlink(path.c_str()); // sin nombre: desaparece al cerrarse
#endif
	broken = !file;
	return file;
}
Disk::~Disk()
{
	if (file)
		fclose(file);
}
int Disk::save(const std::vector<uint8_t> &data)
{
	std::lock_guard<std::mutex> l(lock);
	if (data.size() > SLOT || !open())
		return -1;
	int s = free.empty() ? slots : *free.begin();
	if (fseeko(file, int64_t(s) * SLOT, SEEK_SET) || fwrite(data.data(), 1, data.size(), file) != data.size() || fflush(file)) {
		// Disco lleno: lo demás se queda en la RAM.
		clearerr(file);
		broken = true;
		return -1;
	}
	if (s == slots)
		slots++;
	else
		free.erase(s);
	return s;
}
bool Disk::load(int s, std::vector<uint8_t> &data)
{
	std::lock_guard<std::mutex> l(lock);
	return file && !fseeko(file, int64_t(s) * SLOT, SEEK_SET) && fread(data.data(), 1, data.size(), file) == data.size();
}
void Disk::release(int s)
{
	std::lock_guard<std::mutex> l(lock);
	free.insert(s);
}
size_t Disk::used()
{
	std::lock_guard<std::mutex> l(lock);
	return size_t(slots - free.size()) * SLOT;
}

Block::~Block()
{
	if (slot >= 0)
		disk->release(slot);
}
Data Block::get()
{
	std::lock_guard<std::mutex> l(lock);
	if (ram)
		return ram;
	if (Data d = loaded.lock())
		return d;
	auto d = std::make_shared<std::vector<uint8_t>>(size);
	if (!disk->load(slot, *d))
		return nullptr;
	loaded = d;
	return d;
}

// ---- Cola
Queue::Queue(const std::string &folder) : disk(std::make_shared<Disk>(folder)), writer([this] { spill(); }) {}
Queue::~Queue()
{
	{
		std::lock_guard<std::mutex> l(lock);
		ending = true;
	}
	work.notify_all();
	writer.join();
}
void Queue::add(Reader &r, const uint8_t *data, size_t size, int64_t pts, int64_t dts, bool video, bool key, uint64_t now)
{
	{
		std::lock_guard<std::mutex> l(lock);
		if (feeding.empty() || std::find(feeding.begin(), feeding.end(), &r) == feeding.end())
			return;
		if (feeding[0] != &r) {
			std::erase_if(r.ahead, [&](auto &x) { return x.dts <= last[x.video]; });
			if (dts > last[video])
				r.ahead.push_back({{data, data + size}, pts, dts, video, key, now});
			return;
		}
		put(data, size, pts, dts, video, key, now);
	}
	news.notify_all();
}
void Queue::resign(Reader &r)
{
	std::lock_guard<std::mutex> l(lock);
	bool first_one = !feeding.empty() && feeding[0] == &r;
	std::erase(feeding, &r);
	if (first_one && !feeding.empty()) {
		for (auto &x : feeding[0]->ahead)
			put(x.data.data(), x.data.size(), x.pts, x.dts, x.video, x.key, x.came);
		feeding[0]->ahead.clear();
	}
	r.ahead.clear();
}
void Queue::put(const uint8_t *data, size_t size, int64_t pts, int64_t dts, bool video, bool key, uint64_t now)
{
	if (dts <= last[video])
		return;
	last[video] = dts;
	if (open && open->ram->size() + size > Disk::SLOT) {
		open->size = open->ram->size();
		blocks.push_back(open);
		size_t sum = 0;
		std::erase_if(blocks, [&](auto &w) {
			auto b = w.lock();
			sum += b ? b->size : 0;
			return !b;
		});
		// El recién llenado es el último que se va a leer: es el que conviene guardar.
		if (sum > RAM) {
			full.push_back(open);
			blocks.pop_back();
			work.notify_one();
		}
		open = nullptr;
	}
	if (!open) {
		open = std::make_shared<Block>();
		open->disk = disk;
		open->ram = std::make_shared<std::vector<uint8_t>>();
		open->ram->reserve(std::max(size, Disk::SLOT));
	}
	Packet p{open, open->ram->size(), size, pts, dts, now, video, key};
	open->ram->insert(open->ram->end(), data, data + size);
	packets.push_back(std::move(p));
}
void Queue::spill()
{
	std::unique_lock<std::mutex> l(lock);
	for (;;) {
		work.wait(l, [&] { return ending || !full.empty(); });
		if (ending)
			return;
		auto b = full.front();
		full.pop_front();
		l.unlock();
		int s = b->disk->save(*b->ram); // ya nadie escribe en él
		if (s >= 0) {
			std::lock_guard<std::mutex> g(b->lock);
			b->slot = s;
			b->loaded = b->ram;
			b->ram = nullptr;
		}
		l.lock();
		if (s < 0)
			blocks.push_back(b);
	}
}
void Queue::join(Reader &r)
{
	std::lock_guard<std::mutex> l(lock);
	r.next = first + packets.size();
	readers.insert(&r);
	feeding.push_back(&r);
}
void Queue::leave(Reader &r)
{
	resign(r);
	std::lock_guard<std::mutex> l(lock);
	readers.erase(&r);
	trim();
}
void Queue::trim()
{
	uint64_t least = UINT64_MAX;
	for (auto *r : readers)
		least = std::min(least, r->next);
	while (!packets.empty() && first < least) {
		packets.pop_front();
		first++;
	}
}
bool Queue::peek(const Reader &r, Packet &p)
{
	std::lock_guard<std::mutex> l(lock);
	if (r.next >= first + packets.size())
		return false;
	p = packets[r.next - first];
	return true;
}
void Queue::advance(Reader &r)
{
	std::lock_guard<std::mutex> l(lock);
	r.next++;
	trim();
}
int Queue::seek(Reader &r, uint64_t since)
{
	std::lock_guard<std::mutex> l(lock);
	int skipped = 0;
	for (; r.next < first + packets.size(); r.next++) {
		const Packet &p = packets[r.next - first];
		if (p.key && p.came >= since)
			break;
		skipped += p.video;
	}
	trim();
	return skipped;
}
void Queue::wait(const Reader &r, int ms)
{
	std::unique_lock<std::mutex> l(lock);
	news.wait_for(l, std::chrono::milliseconds(ms), [&] { return r.next < first + packets.size(); });
}
size_t Queue::in_ram()
{
	std::lock_guard<std::mutex> l(lock);
	size_t sum = open ? open->ram->capacity() : 0;
	for (auto &w : blocks)
		if (auto b = w.lock())
			sum += b->size;
	for (auto &b : full)
		sum += b->size;
	return sum;
}
