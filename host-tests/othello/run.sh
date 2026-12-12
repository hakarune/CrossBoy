#!/bin/sh
# Builds and runs the othello rules tests. OthelloCore is freestanding C++17: no
# Arduino, no renderer, no storage.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-othello-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/othello
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  $SRC/OthelloCore.cpp test_othello.cpp -o "$BUILD_DIR/test_othello"
"$BUILD_DIR/test_othello"
