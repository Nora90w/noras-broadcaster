#!/bin/sh
# Compila nora-nucleo.exe para Windows desde Linux/MinGW o MSYS2. $1: carpeta con DLL y cabeceras FFmpeg 8.1. $2: salida.
# En FF_SRC, el código de FFmpeg 8.1 (solo cabeceras).
set -e
aqui=$(cd "$(dirname "$0")" && pwd); dll=$1; sal=${2:-/tmp/nw}; jobs=${NORA_BUILD_JOBS:-4}
mkdir -p "$sal/listo"
as=$(command -v x86_64-w64-mingw32-as || command -v as || true)
objdump=$(command -v x86_64-w64-mingw32-objdump || command -v objdump || true)
dlltool=$(command -v x86_64-w64-mingw32-dlltool || command -v dlltool || true)
cc=$(command -v x86_64-w64-mingw32-gcc-posix || command -v x86_64-w64-mingw32-gcc || command -v gcc || true)
cxx=$(command -v x86_64-w64-mingw32-g++-posix || command -v x86_64-w64-mingw32-g++ || command -v g++ || true)
strip=$(command -v x86_64-w64-mingw32-strip || command -v strip || true)
[ -n "$as" ] || { echo "No encuentro el ensamblador de MinGW" >&2; exit 1; }
[ -n "$objdump" ] || { echo "No encuentro objdump de MinGW" >&2; exit 1; }
[ -n "$dlltool" ] || { echo "No encuentro dlltool de MinGW" >&2; exit 1; }
[ -n "$cc" ] || { echo "No encuentro el compilador C de MinGW" >&2; exit 1; }
[ -n "$cxx" ] || { echo "No encuentro el compilador C++ de MinGW" >&2; exit 1; }
[ -n "$strip" ] || { echo "No encuentro strip de MinGW" >&2; exit 1; }
target=$("$cc" -dumpmachine)
case "$target" in
  *mingw*) ;;
  *) echo "El compilador C no es de destino MinGW: $target" >&2; exit 1 ;;
esac
# CMake en MSYS2 puede convertir la ruta POSIX de command -v a una ruta D:/... que
# no coincide con el montaje real del runner. Pasar el nombre del ejecutable permite
# a CMake resolverlo desde PATH (MSYS2 ya lo expone al proceso).
cc_name=${cc##*/}
cxx_name=${cxx##*/}
echo "Compiladores MinGW: CC=$cc_name ($target) CXX=$cxx_name STRIP=$strip"
for b in avdevice-62 avformat-62 avcodec-62 avutil-60 swresample-6 swscale-9; do
  { echo "LIBRARY $b.dll"; echo EXPORTS; "$objdump" -p "$dll/$b.dll" | awk '/Ordinal\/Name Pointer/{f=1;next} f&&NF==0{exit} f{print "  "$NF}'; } > "$sal/$b.def"
  "$dlltool" -m i386:x86-64 -S "$as" -d "$sal/$b.def" -l "$sal/lib${b%-*}.a"
done
. "$aqui/cabeceras.sh"
cmake -S "$aqui" -B "$sal" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER="$cc_name" -DCMAKE_CXX_COMPILER="$cxx_name" -DFF_SRC="$FF_SRC" -DFF_LIB="$sal" -DCMAKE_CXX_FLAGS="-I$sal/inc" > /dev/null
ninja -j "$jobs" -C "$sal"
"$strip" -o "$sal/listo/nora-nucleo.exe" "$sal/nora-nucleo.exe"
