#!/usr/bin/env bash
# Versuch mit dem Original-lwIP von Espressif (BSD-Lizenz, wird nur zum Testen geladen, nicht ins Projekt übernommen)
set -euo pipefail
cd "$(dirname "$0")"
SRC=${LWIP_SRC:-build/lwip}
if [ ! -d "$SRC/src/core" ]; then
  mkdir -p build
  git clone -q https://github.com/espressif/esp-lwip.git "$SRC"
  git -C "$SRC" checkout -q bff6b7d
fi
mkdir -p build/o
FLAGS="-O1 -g -w -fsanitize=address,undefined -I . -I $SRC/src/include"
for f in init def mem memp netif pbuf tcp tcp_in tcp_out inet_chksum ip stats ipv4/ip4 ipv4/ip4_addr ipv4/ip4_frag; do
  gcc $FLAGS -c "$SRC/src/core/$f.c" -o "build/o/$(basename $f).o" &
done
wait
g++ -std=c++17 $FLAGS ../../src/tcp_care.cpp test_orphans.cpp build/o/*.o -o build/test_orphans
./build/test_orphans
