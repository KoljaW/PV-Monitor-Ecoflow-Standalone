#!/usr/bin/env bash
# Baut und startet die PC-Tests der Kernlogik (g++ oder clang++, C++17).
# ArduinoJson (MIT, Einzel-Header) wird beim ersten Lauf in test/native/vendor geladen.
set -euo pipefail
cd "$(dirname "$0")"
AJ_VERSION=7.2.1
mkdir -p vendor build
if [ ! -f vendor/ArduinoJson.h ]; then
  curl -fsSL -o vendor/ArduinoJson.h \
    "https://github.com/bblanchon/ArduinoJson/releases/download/v${AJ_VERSION}/ArduinoJson-v${AJ_VERSION}.h"
fi
CXX=${CXX:-g++}
SAN=${SAN:--fsanitize=address,undefined}
$CXX -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter $SAN \
  -I ../../lib/pvcore/src -I vendor -I . \
  ../../lib/pvcore/src/*.cpp test_main.cpp -o build/pvcore_tests
TZ=Europe/Berlin ./build/pvcore_tests
