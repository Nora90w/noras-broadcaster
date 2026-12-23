#!/bin/sh
# Arma la carpeta del motor para Linux: libobs, sus módulos y FFmpeg, sin enlaces simbólicos.
# $1: libobs instalado. $2: nora-motor. $3: bibliotecas que cambian de versión entre distribuciones. $4: salida. En NUCLEO, el motor propio (nora-nucleo).
set -e
obs=$1; exe=$2; extra=$3; out=$4
rm -rf "$out"; mkdir -p "$out/bin" "$out/lib/obs-modules/core" "$out/share/obs/obs-modules/core"
cp "$exe" "$out/bin/nora-motor"
[ -z "$NUCLEO" ] || cp "$NUCLEO" "$out/bin/nora-nucleo"
for e in obs-ffmpeg-mux obs-nvenc-test ffmpeg; do cp "$obs/bin/$e" "$out/bin/"; done
for l in libobs.so.30 libobs-opengl.so.30 libavcodec.so.62 libavdevice.so.62 libavfilter.so.11 libavformat.so.62 libavutil.so.60 libswresample.so.6 libswscale.so.9; do cp -L "$obs/lib/$l" "$out/lib/"; done
cp -L "$obs"/lib/libobs-opengl.so.30 "$out/lib/libobs-opengl.so"
for l in libjansson.so.4 libvpl.so.2 libspeexdsp.so.1 libx264.so.164; do cp -L "$extra/$l" "$out/lib/"; done
cp -L "$obs"/lib/obs-modules/core/*.so "$out/lib/obs-modules/core/"
cp -r "$obs/share/obs/libobs" "$out/share/obs/"
for m in "$obs"/share/obs/obs-modules/core/*; do cp -r "$m" "$out/share/obs/obs-modules/core/"; done
find "$out/share" -path '*locale*' -name '*.ini' ! -name 'es-ES.ini' ! -name 'en-US.ini' ! -name 'pt-BR.ini' ! -name 'fr-FR.ini' ! -name 'de-DE.ini' ! -name 'it-IT.ini' ! -name 'pl-PL.ini' ! -name 'tr-TR.ini' ! -name 'ru-RU.ini' ! -name 'id-ID.ini' -delete
find "$out/lib" "$out/bin" -type f -exec strip --strip-unneeded {} +
find "$out" -type f -exec sh -c 'objdump -T "$1" 2>/dev/null | grep -oE "GLIBC_[0-9.]+"' _ {} \; | sort -Vu | tail -1
du -sh "$out"
