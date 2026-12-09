#!/bin/bash
# The Game Boy emulator cores, off the device.
#
# Ported from Ink-boy's integration/host_smoke/. Nothing here emulates the X4
# Pro's HAL: what it proves is that the two VENDORED CORES still compute what
# they computed, which is the half of the Game Boy app that no screen test and
# no device build can speak for.
#
# Four parts:
#   1. the Walnut-CGB bridge runs a synthetic CGB ROM end to end
#   2. the luminance tables equal the per-pixel RGB565 conversion for all
#      65,536 colours, and a run that skips composing most frames ends every
#      frame with byte-identical emulator state to one that composes them all
#   3. CgbDither.h produces exactly the framebuffer of the per-pixel
#      Floyd-Steinberg it replaced, in both orientations and at every scale
#   4. both cores link into one object with no duplicate public symbols --
#      PeanutGB and WalnutCGB are the same header lineage, so this is the
#      check that they can coexist in the firmware at all
#
# Ink-boy's build_and_run.sh also compiled a Peanut-GB core smoke test from
# integration/host_smoke/host_smoke.c. THAT FILE IS NOT IN INK-BOY: the script
# names it and the repository does not contain it, so it was never ported and
# part 4 below is what covers the Peanut-GB object instead. Said out loud here
# rather than silently dropped.
#
#   host-tests/gameboy/run.sh
set -euo pipefail
cd "$(dirname "$0")"
HERE="$(pwd)"
ROOT="$(cd ../.. && pwd)"
# Keyed to this checkout, not just the suite name: two worktrees sharing one
# build dir means one tree can run, and pass, a binary the other built.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CC:-cc}")-gameboy-tests-$(printf '%s' "$ROOT" | cksum | cut -d' ' -f1)"
mkdir -p "$BUILD_DIR"

CORE="$ROOT/src/apps_local/gameboy/core"
PEANUT="$ROOT/lib/PeanutGB/src"
WALNUT="$ROOT/lib/WalnutCGB/src"

# -Wno-unused-parameter: the core's callbacks take the full signature whether
# or not a given build reads every argument, and they are vendored unmodified.
"${CC:-cc}" -std=gnu17 -Wall -Wextra -Wno-unused-parameter -O2 \
  -I"$HERE/stubs" -I"$CORE" -I"$WALNUT" \
  "$CORE/walnut_cgb_impl.c" esp_stubs.c walnut_cgb_smoke.c \
  -o "$BUILD_DIR/walnut_cgb_smoke"
"$BUILD_DIR/walnut_cgb_smoke"

# The equiv test INCLUDES walnut_cgb_impl.c (it reads the bridge's statics), so
# the bridge is not compiled separately here: doing both is a duplicate-symbol
# link error, not a stricter test.
"${CC:-cc}" -std=gnu17 -Wall -Wextra -Wno-unused-parameter -O2 \
  -I"$HERE/stubs" -I"$CORE" -I"$WALNUT" \
  esp_stubs.c walnut_cgb_equiv_test.c \
  -o "$BUILD_DIR/walnut_cgb_equiv"
"$BUILD_DIR/walnut_cgb_equiv"

"${CXX:-c++}" -std=c++17 -Wall -Wextra -O2 \
  -I"$ROOT/src/apps_local/gameboy" -I"$CORE" \
  cgb_dither_test.cpp -o "$BUILD_DIR/cgb_dither"
"$BUILD_DIR/cgb_dither"

# The app's own freestanding halves: the cartridge header, the save paths and
# the settings file format. No storage and no renderer, which is why they were
# lifted out of the activity in the first place.
APP="$ROOT/src/apps_local/gameboy"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 \
  -I"$APP" \
  "$APP/GameBoyRom.cpp" "$APP/GameBoySettings.cpp" "$APP/GameBoyLibrary.cpp" test_gameboy.cpp \
  -o "$BUILD_DIR/test_gameboy"
"$BUILD_DIR/test_gameboy"

# The HID report-map parser and the gamepad decoder, from the SDK fork. It is
# freestanding on purpose -- no NimBLE, no Arduino -- which is what lets a
# descriptor's bytes be checked against the layout they describe without a
# radio. The descriptors themselves are in descriptors/, with their provenance.
BLEHID="$ROOT/freeink-sdk/libs/network/BleKeyboardHost"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 \
  -I"$BLEHID/include" -I"$HERE" \
  "$BLEHID/src/HidGamepad.cpp" test_gamepad.cpp \
  -o "$BUILD_DIR/test_gamepad"
"$BUILD_DIR/test_gamepad"

# Which of those buttons the PLAYER wants to be A: the default tables, the
# "press the button for A" learner, and the merge that lets a pad, a finger and
# the two side keys drive one game at once. Freestanding over the SDK's decoder,
# so the whole of it runs without a radio.
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 \
  -I"$APP" -I"$BLEHID/include" \
  "$BLEHID/src/HidGamepad.cpp" "$APP/ControllerMap.cpp" test_controllermap.cpp \
  -o "$BUILD_DIR/test_controllermap"
"$BUILD_DIR/test_controllermap"

# The mapping store's file format: the round trip, every refusal, and the
# fallbacks a pad with no stored mapping walks through. Freestanding for the
# same reason the settings file's test is -- a store that loads wrong on the
# card looks on the device like a pad the player never taught.
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 \
  -I"$APP" -I"$BLEHID/include" \
  "$APP/ControllerStore.cpp" "$APP/ControllerMap.cpp" "$BLEHID/src/HidGamepad.cpp" \
  test_controllerstore.cpp \
  -o "$BUILD_DIR/test_controllerstore"
"$BUILD_DIR/test_controllerstore"

# Both cores in one relocatable link. PEANUT_GB_HEADER_ONLY is NOT set here on
# purpose: this is the compile that emits the core's definitions, and the point
# is that the two of them do not collide.
"${CC:-cc}" -std=gnu17 -Wall -Wextra -Wno-unused-parameter -O2 \
  -I"$PEANUT" -c "$CORE/peanut_gb_impl.c" -o "$BUILD_DIR/peanut_core.o"
"${CC:-cc}" -std=gnu17 -Wall -Wextra -Wno-unused-parameter -O2 \
  -I"$HERE/stubs" -I"$CORE" -I"$WALNUT" \
  -c "$CORE/walnut_cgb_impl.c" -o "$BUILD_DIR/walnut_core.o"
"${CC:-cc}" -r "$BUILD_DIR/peanut_core.o" "$BUILD_DIR/walnut_core.o" -o "$BUILD_DIR/both_cores.o"
echo "gameboy: dual-core relocatable link passed (no duplicate symbols)"
