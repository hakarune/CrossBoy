#!/bin/sh
# PET's logic tests: state, care, games and the reading adapter. No device, no
# SD card. Ported from CrossNext's host-tests/pet; the screen, pack and
# storage suites there need CrossNext's renderer stubs and SD fixtures and are
# not carried.
#
#   host-tests/pet/run.sh
set -e
cd "$(dirname "$0")"
ROOT=$(cd ../.. && pwd)
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-pet-tests-$(echo "$ROOT" | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
PET=../../src/apps_local/pet
SDK=../../freeink-sdk/libs/ui/FreeInkUI/include
ICONS=../../freeink-sdk/libs/assets/Icons/include
# PET's care clock reads local time (night rest); the expectations are UTC.
export TZ=UTC0
FLAGS="-std=c++17 -O1 -Wall -Wextra -Werror -Wno-comment"

run() {
  name=$1
  shift
  "${CXX:-c++}" $FLAGS -I"$SDK" -I"$ICONS" -I../../lib/Utf8 -I../../lib/GfxRenderer "$@" -o "$BUILD_DIR/$name"
  "$BUILD_DIR/$name"
}

run reading test_reading.cpp $PET/PetReadingDays.cpp
for t in state provisions games animation rest_transition companion clock_budget feeding curiosity reactions \
  catalog_retirement; do
  run "$t" "test_$t.cpp" $PET/PetState.cpp $PET/PetStrings.cpp ../../lib/Utf8/Utf8.cpp
done
# Skips itself unless PET_ART_DIR names a copy of /apps/pet-v2.
run art_pack test_art_pack.cpp
echo "pet: all suites passed"
