#!/bin/sh
# Compila nora-motor.exe desde Linux. Necesita el zip oficial de OBS abierto en $1 y el código de libobs en $2.
# En FF_SRC, el código de FFmpeg 8.1 (solo cabeceras). Pide también libcurl4-openssl-dev, por las suyas.
set -e
aqui=$(cd "$(dirname "$0")" && pwd); obs=$1; src=$2; sal=${3:-/tmp/obs/bw}
mkdir -p "$sal"
biblioteca() {
  { echo "LIBRARY $1.dll"; echo EXPORTS; x86_64-w64-mingw32-objdump -p "$obs/bin/64bit/$1.dll" | awk '/Ordinal\/Name Pointer/{f=1;next} f&&NF==0{exit} f{print "  "$NF}'; } > "$sal/$1.def"
  x86_64-w64-mingw32-dlltool -d "$sal/$1.def" -l "$sal/$2"
}
biblioteca obs libobs.a; biblioteca avformat-62 libavformat.a; biblioteca avcodec-62 libavcodec.a; biblioteca avutil-60 libavutil.a
. "$aqui/cabeceras.sh"
cmake -S "$aqui" -B "$sal" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix \
  -DOBS_SRC="$src" -DOBS_CONF="${OBS_CONF:-/tmp/obs/b33/config}" -DOBS_LIB="$sal/libobs.a" -DFF_SRC="$FF_SRC" -DFF_LIB="$sal" -DCMAKE_CXX_FLAGS="-I$sal/inc" > /dev/null
ninja -C "$sal"
