#!/bin/sh
# Compila nora-nucleo para cualquier Linux con glibc 2.34 o más nueva. $1: salida.
# En FF_SRC, el código de FFmpeg 8.1 (solo cabeceras); en FF_LIB, sus bibliotecas.
# Pide: pip install ziglang, libpango1.0-dev, libegl-dev, libgl-dev, libx11-dev, libxext-dev, libxcomposite-dev, libxfixes-dev, libxrandr-dev y libcurl4-openssl-dev.
set -e
aqui=$(cd "$(dirname "$0")" && pwd); sal=${1:-/tmp/obs/nlz}
mkdir -p "$sal/inc"
. "$aqui/../motor/cabeceras.sh"
for d in X11 EGL KHR GL; do ln -sfn /usr/include/$d "$sal/inc/$d"; done
for c in cc c++; do printf '#!/bin/sh\nexec python3 -m ziglang %s -target x86_64-linux-gnu.2.34 "$@"\n' $c > "$sal/zig-$c"; chmod +x "$sal/zig-$c"; done
cmake -S "$aqui" -B "$sal" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON -DCMAKE_C_COMPILER="$sal/zig-cc" -DCMAKE_CXX_COMPILER="$sal/zig-c++" \
  -DCMAKE_C_FLAGS="-I$sal/inc" -DCMAKE_CXX_FLAGS="-I$sal/inc" -DCMAKE_EXE_LINKER_FLAGS="-L/usr/lib/x86_64-linux-gnu -s" \
  -DFF_SRC="$FF_SRC" -DFF_LIB="$FF_LIB" > /dev/null
ninja -C "$sal"
