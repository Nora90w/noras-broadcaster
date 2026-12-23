// Convierte cualquier sonido a estéreo de 32 bits con coma.
#pragma once
extern "C" {
#include <libswresample/swresample.h>
}

/// FFmpeg baja 3 dB el sonido de un solo canal al repartirlo en dos. Aquí va entero a los dos lados, como en OBS.
/// Devuelve nullptr si no se puede.
inline SwrContext *to_stereo(const AVChannelLayout &from, AVSampleFormat sample, int rate, int out_rate)
{
	AVChannelLayout to = AV_CHANNEL_LAYOUT_STEREO;
	SwrContext *s = nullptr;
	if (swr_alloc_set_opts2(&s, &to, AV_SAMPLE_FMT_FLT, out_rate, &from, sample, rate, 0, nullptr) < 0)
		return nullptr;
	static const double BOTH[2] = {1, 1};
	if ((from.nb_channels == 1 && swr_set_matrix(s, BOTH, 1) < 0) || swr_init(s) < 0)
		swr_free(&s);
	return s;
}
