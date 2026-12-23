#!/bin/sh
# Compila nora-motor para cualquier Linux con glibc 2.34 o más nueva. Pide: pip install ziglang, libx11-dev, libxcb1-dev.
# En FF_SRC, el código de FFmpeg 8.1 (solo cabeceras); en FF_LIB, sus bibliotecas. Pide también libcurl4-openssl-dev.
# $1: código de libobs. $2: carpeta donde se compiló libobs (con config/ y libobs/libobs.so). $3: salida.
set -e
aqui=$(cd "$(dirname "$0")" && pwd); src=$1; lib=$2; sal=${3:-/tmp/obs/bmz}
mkdir -p "$sal/inc"
. "$aqui/cabeceras.sh"
for d in X11 xcb simde; do [ -d /usr/include/$d ] && ln -sfn /usr/include/$d "$sal/inc/$d"; done
printf '#!/bin/sh\nexec python3 -m ziglang c++ -target x86_64-linux-gnu.2.34 "$@"\n' > "$sal/zigcxx"; chmod +x "$sal/zigcxx"
cmake -S "$aqui" -B "$sal" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$sal/zigcxx" -DCMAKE_CXX_FLAGS="-I$sal/inc" \
  -DCMAKE_EXE_LINKER_FLAGS="-L/usr/lib/x86_64-linux-gnu -Wl,--allow-shlib-undefined" \
  -DOBS_SRC="$src" -DOBS_CONF="$lib/config" -DOBS_LIB="$lib/libobs/libobs.so" -DFF_SRC="$FF_SRC" -DFF_LIB="${FF_LIB:-$lib/lib}" > /dev/null
ninja -C "$sal"
