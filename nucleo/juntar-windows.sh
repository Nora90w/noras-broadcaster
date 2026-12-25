#!/bin/sh
# Arma la carpeta del motor para Windows. $1: carpeta con las DLL de FFmpeg y ffmpeg.exe. $2: nora-nucleo.exe. $3: salida.
set -e
dll=$1; exe=$2; out=$3
rm -rf "$out"; mkdir -p "$out/bin/64bit"
for f in avcodec-62.dll avdevice-62.dll avfilter-11.dll avformat-62.dll avutil-60.dll swresample-6.dll swscale-9.dll libx264-164.dll librist.dll srt.dll libcurl.dll zlib.dll ffmpeg.exe; do cp "$dll/$f" "$out/bin/64bit/"; done
cp "$exe" "$out/bin/64bit/nora-nucleo.exe"
du -sh "$out"
