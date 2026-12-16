#!/bin/sh
# Builds and runs the Artillery rules tests. ArtilleryCore is freestanding C++17.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-artillery-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/artillery
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC test_artillery.cpp $SRC/ArtilleryCore.cpp -o "$BUILD_DIR/test_artillery"
"$BUILD_DIR/test_artillery"
