#!/bin/sh
# Compila nora-nucleo.exe desde Linux. $1: carpeta con las DLL de FFmpeg 8.1 (el bin/64bit del motor). $2: salida.
# En FF_SRC, el código de FFmpeg 8.1 (solo cabeceras).
set -e
aqui=$(cd "$(dirname "$0")" && pwd); dll=$1; sal=${2:-/tmp/nw}
mkdir -p "$sal/listo"
for b in avdevice-62 avformat-62 avcodec-62 avutil-60 swresample-6 swscale-9; do
  { echo "LIBRARY $b.dll"; echo EXPORTS; x86_64-w64-mingw32-objdump -p "$dll/$b.dll" | awk '/Ordinal\/Name Pointer/{f=1;next} f&&NF==0{exit} f{print "  "$NF}'; } > "$sal/$b.def"
  x86_64-w64-mingw32-dlltool -d "$sal/$b.def" -l "$sal/lib${b%-*}.a"
done
. "$aqui/../motor/cabeceras.sh"
cmake -S "$aqui" -B "$sal" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix -DFF_SRC="$FF_SRC" -DFF_LIB="$sal" -DCMAKE_CXX_FLAGS="-I$sal/inc" > /dev/null
ninja -C "$sal"
x86_64-w64-mingw32-strip -o "$sal/listo/nora-nucleo.exe" "$sal/nora-nucleo.exe"
