#!/bin/sh
# Builds and runs the art list tests: the parser, folder lock, name rules and
# CRC-32 behind Reading Quest's and PET's art download.
#
#   host-tests/artpack/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-artpack-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
CORE=../../src/apps_local/art
CC="${CXX:-c++}"
"$CC" -std=c++17 -O2 -Wall -Wextra -Werror -I"$CORE" test_manifest.cpp "$CORE/ArtManifest.cpp" -o "$BUILD_DIR/test_manifest"
"$BUILD_DIR/test_manifest"
