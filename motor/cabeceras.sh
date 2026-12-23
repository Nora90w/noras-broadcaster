# Para windows.sh y linux.sh. Deja en $sal/inc las cabeceras de libcurl, y en FF_SRC la que FFmpeg escribe al configurarse.
: "${FF_SRC:?Falta FF_SRC: el código de FFmpeg 8.1}"
mkdir -p "$sal/inc"
ln -sfn "$(dirname "$(find /usr/include -path '*/curl/curl.h' | head -1)")" "$sal/inc/curl"
[ -f "$FF_SRC/libavutil/avconfig.h" ] || printf '#define AV_HAVE_BIGENDIAN 0\n#define AV_HAVE_FAST_UNALIGNED 1\n' > "$FF_SRC/libavutil/avconfig.h"
