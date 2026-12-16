#!/bin/sh
# Builds and runs the Shogi rules and computer-player tests. ShogiCore and
# ShogiBrain are freestanding C++17: no Arduino, no renderer, no storage.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-shogi-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/shogi
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  $SRC/ShogiCore.cpp $SRC/ShogiBrain.cpp test_shogi.cpp -o "$BUILD_DIR/test_shogi"
"$BUILD_DIR/test_shogi"
