#!/bin/sh
# Compila para Linux con glibc 2.35 o más nueva: Ubuntu 22.04, Debian 12, Fedora 36, Mint 21 y posteriores.
# Pide: pip install ziglang, cargo install cargo-zigbuild y el motor armado en bin/motor-linux (nucleo/linux.sh y nucleo/juntar-linux.sh).
set -e
cd "$(dirname "$0")/.."
(cd .. && npm run build)
cargo zigbuild --release --target x86_64-unknown-linux-gnu.2.35 --features tauri/custom-protocol
# linuxdeploy necesita encontrar las bibliotecas del motor.
export LD_LIBRARY_PATH="$PWD/bin/motor-linux/lib"
npx tauri bundle --target x86_64-unknown-linux-gnu "$@"
