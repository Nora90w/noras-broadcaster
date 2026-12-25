#!/bin/sh
# Compila eSpeak NG, la voz compacta del bot, para Linux y Windows. Sin salida de sonido propia: entrega el WAV y la app lo reproduce.
# Pide cmake, mingw-w64 y curl. Deja todo en src-tauri/bin/voz-linux y voz-windows.
set -e
aqui=$(cd "$(dirname "$0")" && pwd); tmp=${1:-/tmp/nora-voz}; bin="$aqui/../src-tauri/bin"
mkdir -p "$tmp/espeak" "$tmp/sonic"
curl -fsSL https://github.com/espeak-ng/espeak-ng/archive/refs/tags/1.52.0.tar.gz | tar xz -C "$tmp/espeak" --strip 1
curl -fsSL https://github.com/waywardgeek/sonic/archive/fbf75c3d6d846bad3bb3d456cbc5d07d9fd8c104.tar.gz | tar xz -C "$tmp/sonic" --strip 1
op="-DCMAKE_BUILD_TYPE=MinSizeRel -DBUILD_SHARED_LIBS=OFF -DUSE_LIBPCAUDIO=OFF -DUSE_MBROLA=OFF -DUSE_ASYNC=OFF -DFETCHCONTENT_SOURCE_DIR_SONIC-GIT=$tmp/sonic"
# El diccionario ampliado del ruso pesa 8 MB. Los del chino mandarín y el cantonés sí van.
cmake -S "$tmp/espeak" -B "$tmp/linux" $op -DEXTRA_ru=OFF > /dev/null
cmake --build "$tmp/linux" -j4 > /dev/null
cmake -S "$tmp/espeak" -B "$tmp/windows" $op -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix \
  -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY -DCMAKE_EXE_LINKER_FLAGS="-static -s" > /dev/null
cmake --build "$tmp/windows" -j4 --target espeak-ng-bin > /dev/null
for s in linux windows; do rm -rf "$bin/voz-$s"; mkdir -p "$bin/voz-$s"; cp -r "$tmp/linux/espeak-ng-data" "$bin/voz-$s/"; done
cp "$tmp/linux/src/espeak-ng" "$bin/voz-linux/"; strip "$bin/voz-linux/espeak-ng"
cp "$tmp/windows/src/espeak-ng.exe" "$bin/voz-windows/"
# Las voces nuevas (Supertonic 3) usan ONNX Runtime (MIT). La app baja los modelos cuando la persona los pide.
ort=https://github.com/microsoft/onnxruntime/releases/download
curl -fsSL -o "$tmp/ort.zip" $ort/v1.22.1/onnxruntime-win-x64-1.22.1.zip; curl -fsSL -o "$tmp/ort.tgz" $ort/v1.22.0/onnxruntime-linux-x64-1.22.0.tgz
echo "855276cd4be3cda14fe636c69eb038d75bf5bcd552bda1193a5d79c51f436dfe  $tmp/ort.zip
8344d55f93d5bc5021ce342db50f62079daf39aaafb5d311a451846228be49b3  $tmp/ort.tgz" | sha256sum -c -
rm -rf "$tmp/ort"; mkdir -p "$tmp/ort"; unzip -qo "$tmp/ort.zip" -d "$tmp/ort"; tar xzf "$tmp/ort.tgz" -C "$tmp/ort"
w=$(ls -d "$tmp"/ort/onnxruntime-win*); l=$(ls -d "$tmp"/ort/onnxruntime-linux*)
g++ -std=c++20 -O2 -s "$aqui/nora-voz.cpp" -I"$l/include" -L"$l/lib" -lonnxruntime -Wl,-rpath,'$ORIGIN' -o "$bin/voz-linux/nora-voz"
cp -L "$l/lib/libonnxruntime.so.1" "$bin/voz-linux/"
x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -D_stdcall=__stdcall -static -s -DNOMINMAX -DUNICODE "$aqui/nora-voz.cpp" -isystem "$w/include" "$w/lib/onnxruntime.dll" -o "$bin/voz-windows/nora-voz.exe"
cp "$w/lib/onnxruntime.dll" "$bin/voz-windows/"
cp "$w/LICENSE" "$aqui/../src-tauri/licencias/onnxruntime.txt"
du -sh "$bin"/voz-*
