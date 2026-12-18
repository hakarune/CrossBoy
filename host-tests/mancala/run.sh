#!/bin/sh
# Builds and runs the Mancala rules and computer-player tests. MancalaCore and
# MancalaBrain are freestanding C++17 headers: no Arduino, no renderer, no storage.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-mancala-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/mancala
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC test_mancala.cpp -o "$BUILD_DIR/test_mancala"
"$BUILD_DIR/test_mancala"
