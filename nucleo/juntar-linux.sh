#!/bin/sh
# Arma la carpeta del motor para Linux, sin enlaces simbólicos. $1: carpeta con bin/ffmpeg y lib/ (FFmpeg y x264). $2: nora-nucleo. $3: salida.
set -e
ff=$1; exe=$2; out=$3
rm -rf "$out"; mkdir -p "$out/bin" "$out/lib"
cp "$exe" "$out/bin/nora-nucleo"; cp "$ff/bin/ffmpeg" "$out/bin/"
curl -fsSL --retry 3 https://curl.se/ca/cacert.pem -o "$out/bin/cacert.pem"
test -s "$out/bin/cacert.pem"
for l in libavcodec.so.62 libavdevice.so.62 libavfilter.so.11 libavformat.so.62 libavutil.so.60 libswresample.so.6 libswscale.so.9 libx264.so.164; do cp -L "$ff/lib/$l" "$out/lib/"; done
find "$out" -type f -exec strip --strip-unneeded {} +
find "$out" -type f -exec sh -c 'objdump -T "$1" 2>/dev/null | grep -oE "GLIBC_[0-9.]+"' _ {} \; | sort -Vu | tail -1
du -sh "$out"
