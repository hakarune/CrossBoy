#!/bin/sh
# Builds and runs the Wallpaper Finder's tests: each site's list reader, the
# five picks kept per site, the saved file's name, and the sources file.
#
#   host-tests/wallfind/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-wallfind-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
CORE=../../src/apps_local/wallfind
JSON=../../freeink-sdk/libs/network/JsonSax
CC="${CXX:-c++}"
"$CC" -std=c++17 -O2 -Wall -Wextra -Werror -I"$CORE" -I"$JSON/include" test_wallfind.cpp "$CORE/WallFindCore.cpp" \
  "$JSON/src/StreamingJsonParser.cpp" -o "$BUILD_DIR/test_wallfind"
"$BUILD_DIR/test_wallfind"
