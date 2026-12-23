#pragma once
#include "nucleo.h"
extern "C" {
#include <libavcodec/bsf.h>
#include <libavformat/avformat.h>
}

class Output : public Taker {
public:
	Str id, canvas, path;
	std::shared_ptr<Encoder> video;
	std::vector<std::shared_ptr<Encoder>> audio;
	std::atomic<bool> done{false};
	uint64_t last = 0, at = 0;
	/// Empieza a recibir. En falso, deja el motivo en `why`.
	virtual bool begin(Str &why);
	virtual void stop(bool now) = 0;
	virtual void pause(bool) {}
	virtual void cut() {}
	virtual uint64_t bytes() { return 0; }
	virtual uint64_t frames() { return 0; }
	virtual void stats(json &) {}
	void say(const char *state, json more = json::object());

protected:
	void finish(const Str &error, const Str &detail);
	void detach();
};
std::shared_ptr<Output> make_sender(const Str &url, const Str &key, uint32_t delay, int tries, int pause);
void sender_stats(json &out);
