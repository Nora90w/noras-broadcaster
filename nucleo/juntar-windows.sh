#!/bin/sh
# $1: DLL de FFmpeg 8.1 shared; $2: nora-nucleo.exe; $3: salida; $4: DLL de libcurl y dependencias.
set -e
dll=$1; exe=$2; out=$3; curl=$4
[ -n "$curl" ] || { echo "Falta el directorio de libcurl para Windows" >&2; exit 1; }
rm -rf "$out"; mkdir -p "$out/bin/64bit"
for f in avcodec-62.dll avdevice-62.dll avfilter-11.dll avformat-62.dll avutil-60.dll swresample-6.dll swscale-9.dll ffmpeg.exe; do cp "$dll/$f" "$out/bin/64bit/"; done
cp "$exe" "$out/bin/64bit/nora-nucleo.exe"
curl -fsSL --retry 3 https://curl.se/ca/cacert.pem -o "$out/bin/64bit/cacert.pem"
test -s "$out/bin/64bit/cacert.pem"
cp "$curl/libcurl-4.dll" "$out/bin/64bit/libcurl.dll"
for f in libbrotlicommon.dll libbrotlidec.dll libcrypto-4-x64.dll libiconv-2.dll libidn2-0.dll libintl-8.dll libnghttp2-14.dll libnghttp3-9.dll libngtcp2-16.dll libngtcp2_crypto_ossl-0.dll libpsl-5.dll libssh2-1.dll libssl-4-x64.dll libunistring-5.dll libz-1.dll libzstd.dll; do cp "$curl/$f" "$out/bin/64bit/"; done
du -sh "$out"
