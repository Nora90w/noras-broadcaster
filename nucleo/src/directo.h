#pragma once
#include "nucleo.h"
extern "C" {
#include <libavcodec/avcodec.h>
}
/// Un codificador de la gráfica al que se le habla directo, sin pasar por FFmpeg.
/// NVIDIA, para gastar menos memoria. Intel, porque el FFmpeg de Windows que acompaña a la app no lo trae.
class Direct {
public:
	virtual ~Direct() = default;
	/// Entra un cuadro NV12: con Intel, de la RAM; con NVIDIA, una textura de la tarjeta. Salen cero o más paquetes, con `pts` y `dts` contados en cuadros.
	virtual bool encode(const AVFrame &f, int64_t index, bool key, std::vector<std::shared_ptr<AVPacket>> &out) = 0;
	/// Cambia los kbps sin cortar el video: `share` es la parte de lo pedido, hasta 1. Falso si no se puede.
	virtual bool rate(double) { return false; }
	std::vector<uint8_t> extra; // encabezados que piden los archivos y los servidores
};
/// `codec`: h264, hevc o av1. `fps`/`den`: cuadros por segundo, ya divididos.
std::unique_ptr<Direct> open_intel(const Str &codec, int w, int h, int fps, int den, const json &settings, Str &why);
/// `codec`: h264 o hevc.
std::unique_ptr<Direct> open_nvidia(const Str &codec, int w, int h, int fps, int den, const json &settings, Str &why);
/// 1 si hay una tarjeta de NVIDIA que comprime en ese códec, 0 si no, -1 si su controlador es muy viejo para saberlo así.
int nvidia_has(const Str &codec, Str &why);
