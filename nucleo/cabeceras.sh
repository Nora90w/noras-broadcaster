#!/bin/sh
# Deja las cabeceras de libcurl y FFmpeg listas para Windows y Linux.
set -e
: "${FF_SRC:?Falta FF_SRC: las cabeceras de FFmpeg 8.1}"
mkdir -p "$sal/inc"
curl_header=$(find /usr/include /mingw64/include -path '*/curl/curl.h' -print -quit 2>/dev/null || true)
[ -n "$curl_header" ] || { echo "Faltan las cabeceras de libcurl" >&2; exit 1; }
rm -rf "$sal/inc/curl"
ln -sfn "$(dirname "$curl_header")" "$sal/inc/curl"
[ -f "$FF_SRC/libavutil/avconfig.h" ] || printf '#define AV_HAVE_BIGENDIAN 0\n#define AV_HAVE_FAST_UNALIGNED 1\n' > "$FF_SRC/libavutil/avconfig.h"
