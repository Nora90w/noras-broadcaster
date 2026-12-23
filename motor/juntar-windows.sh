#!/bin/sh
# Arma la carpeta del motor para Windows con lo justo del paquete oficial de OBS: sin Qt, sin Chromium y sin símbolos.
set -e
obs=$1; exe=$2; out=$3
rm -rf "$out"; mkdir -p "$out/bin/64bit" "$out/core" "$out/data"
for d in obs libobs-d3d11 libobs-winrt avcodec-62 avdevice-62 avfilter-11 avformat-62 avutil-60 swresample-6 swscale-9 libx264-164 librist srt libcurl w32-pthreads zlib; do cp "$obs/bin/64bit/$d.dll" "$out/bin/64bit/"; done
for e in obs-ffmpeg-mux obs-nvenc-test obs-amf-test obs-qsv-test; do cp "$obs/bin/64bit/$e.exe" "$out/bin/64bit/"; done
cp "$exe" "$out/bin/64bit/"
x86_64-w64-mingw32-strip "$out/bin/64bit/nora-motor.exe"
# El motor propio va al lado: usa las mismas bibliotecas de FFmpeg.
[ -n "$NUCLEO" ] && cp "$NUCLEO" "$out/bin/64bit/nora-nucleo.exe"
for m in obs-nvenc obs-qsv11 obs-ffmpeg obs-x264 obs-outputs obs-filters obs-transitions image-source text-freetype2 win-capture win-dshow win-wasapi obs-text; do cp -r "$obs/core/$m" "$out/core/"; done
cp -r "$obs/data/libobs" "$out/data/"
find "$out" -name '*.pdb' -delete
find "$out/core" -path '*locale*' -name '*.ini' ! -name 'es-ES.ini' ! -name 'en-US.ini' ! -name 'pt-BR.ini' ! -name 'fr-FR.ini' ! -name 'de-DE.ini' ! -name 'it-IT.ini' ! -name 'pl-PL.ini' ! -name 'tr-TR.ini' ! -name 'ru-RU.ini' ! -name 'id-ID.ini' -delete
du -sh "$out"
