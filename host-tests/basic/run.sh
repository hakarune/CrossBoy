#!/bin/sh
# BASIC, checked without a panel: the interpreter and the terminal are
# freestanding C++17 for exactly this reason. Whole programs run on the host
# through the same Terminal the device draws, and the transcript is compared
# byte for byte: every statement, every function, operator precedence, the
# MS number-formatting rules, FOR edge cases, nested GOSUB, and the errors.
#
#   host-tests/basic/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-basic-tests-$(cd ../.. && pwd | cksum | cut -d' ' -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/basic

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  test_basic.cpp "$SRC/BasicInterpreter.cpp" "$SRC/BasicTerminal.cpp" \
  "$SRC/BasicFormat.cpp" "$SRC/BasicPrograms.cpp" \
  -o "$BUILD_DIR/test_basic"
"$BUILD_DIR/test_basic"
