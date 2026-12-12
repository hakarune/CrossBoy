#!/bin/sh
# Builds and runs the game2048 rules tests. Game2048Core is freestanding C++17: no
# Arduino, no renderer, no storage.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-game2048-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/game2048
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  $SRC/Game2048Core.cpp test_game2048.cpp -o "$BUILD_DIR/test_game2048"
"$BUILD_DIR/test_game2048"
