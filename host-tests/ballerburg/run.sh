#!/bin/sh
# Builds and runs the Ballerburg-lite rules tests. BallerburgCore is freestanding C++17.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-ballerburg-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/ballerburg
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC test_ballerburg.cpp $SRC/BallerburgCore.cpp -o "$BUILD_DIR/test_ballerburg"
"$BUILD_DIR/test_ballerburg"
