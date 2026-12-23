// El mezclador: junta los sonidos en seis pistas, a su hora.
#pragma once
#include <atomic>
#include "nucleo.h"

/// Recibe cada bloque ya mezclado: seis pistas, dos canales intercalados.
class Listener {
public:
	virtual ~Listener() = default;
	virtual void hear(const float *const mix[TRACKS], int n, uint64_t ts) = 0;
};
void listen(Listener *l);
void unlisten(Listener *l);
/// Reproduce por el aparato elegido para escuchar. Vacío si no hay.
std::function<void(const float *, int)> open_speaker();

/// Procesa un bloque de dos canales intercalados.
struct SoundFilter {
	virtual ~SoundFilter() = default;
	virtual void run(float *s, int n) = 0;
	bool on = true;
};
/// Lo que entra de una fuente. Quien captura llama a `write` desde su propio hilo.
struct Line {
public:
	/// `ts`: cuándo sonó la primera muestra. Dos canales, 48 kHz.
	void write(const float *s, int n, uint64_t ts);
	std::mutex lock;
	std::deque<float> held;
	uint64_t head = 0; // hora de la primera muestra guardada
	uint64_t next = 0; // hora esperada de la próxima
	bool wanted = false; // suena siempre, esté o no en una escena
	std::atomic<float> level{0}; // cuánto suena por estar en la escena que se ve: 0 a 1, para las transiciones
	float volume = 1, balance = 0.5f, now_l = 0, now_r = 0;
	bool mute = false, mono = false;
	int tracks = 1, monitor = 0;
	int64_t shift = 0;
	float peak = -INFINITY;
	std::vector<std::shared_ptr<SoundFilter>> filters;
	std::vector<float> last; // último bloque, para el compresor que atenúa con otra fuente
	std::function<void(const float *, int)> speaker;
};
