#!/bin/sh
# Builds and runs the Apple II emulator tests. The CPU, the machine, the Disk II
# and the video are freestanding C++17: no Arduino, no renderer, no storage.
#
# Optional: set A2_FUNCTIONAL_TEST to the path of Klaus Dormann's
# 6502_functional_test.bin (GPL-3.0, not shipped here) and the CPU runs it too.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-apple2-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/apple2
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  $SRC/Cpu6502.cpp $SRC/DiskII.cpp $SRC/Apple2Machine.cpp $SRC/Apple2Video.cpp $SRC/Apple2Keyboard.cpp \
  $SRC/Apple2Library.cpp test_apple2.cpp -o "$BUILD_DIR/test_apple2"
"$BUILD_DIR/test_apple2"

# The PC-side A2R converter (tools_local/apple2/a2r2disk.py), on flux it builds.
PY="$(command -v python3 || command -v python || true)"
if [ -n "$PY" ]; then
  "$PY" test_a2r.py
elif [ -n "${CI:-}" ]; then
  echo "FAIL a2r converter: no python3, and this is CI: the suite must run here"
  exit 1
else
  echo "SKIP a2r converter: no python3 (in CI it is a failure)"
fi
