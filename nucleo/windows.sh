#!/bin/sh
# Compila nora-nucleo.exe para Windows desde Linux/MinGW o MSYS2. $1: carpeta con DLL y cabeceras FFmpeg 8.1. $2: salida.
# En FF_SRC, el código de FFmpeg 8.1 (solo cabeceras).
set -e
aqui=$(cd "$(dirname "$0")" && pwd); dll=$1; sal=${2:-/tmp/nw}; jobs=${NORA_BUILD_JOBS:-4}
mkdir -p "$sal/listo"
as=$(command -v x86_64-w64-mingw32-as || command -v as || true)
objdump=$(command -v x86_64-w64-mingw32-objdump || command -v objdump || true)
dlltool=$(command -v x86_64-w64-mingw32-dlltool || command -v dlltool || true)
[ -n "$as" ] || { echo "No encuentro el ensamblador de MinGW" >&2; exit 1; }
[ -n "$objdump" ] || { echo "No encuentro objdump de MinGW" >&2; exit 1; }
[ -n "$dlltool" ] || { echo "No encuentro dlltool de MinGW" >&2; exit 1; }
for b in avdevice-62 avformat-62 avcodec-62 avutil-60 swresample-6 swscale-9; do
  { echo "LIBRARY $b.dll"; echo EXPORTS; "$objdump" -p "$dll/$b.dll" | awk '/Ordinal\/Name Pointer/{f=1;next} f&&NF==0{exit} f{print "  "$NF}'; } > "$sal/$b.def"
  "$dlltool" -m i386:x86-64 -S "$as" -d "$sal/$b.def" -l "$sal/lib${b%-*}.a"
done
. "$aqui/cabeceras.sh"
cmake -S "$aqui" -B "$sal" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix -DFF_SRC="$FF_SRC" -DFF_LIB="$sal" -DCMAKE_CXX_FLAGS="-I$sal/inc" > /dev/null
ninja -j "$jobs" -C "$sal"
x86_64-w64-mingw32-strip -o "$sal/listo/nora-nucleo.exe" "$sal/nora-nucleo.exe"
