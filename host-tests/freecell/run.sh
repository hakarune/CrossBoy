#!/usr/bin/env bash
# FREECELL's rules: the Windows deals, moves, undo and the save. Freestanding:
# no Arduino, no renderer.
set -euo pipefail
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-freecell-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/freecell
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I"$SRC" "$SRC/FreeCellCore.cpp" test_freecell.cpp -o "$BUILD_DIR/test_freecell"
"$BUILD_DIR/test_freecell"
