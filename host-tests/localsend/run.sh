#!/bin/sh
# Builds and runs the LocalSend protocol tests: discovery JSON, HTTP request
# heads, chunked bodies, offers, upload checks and file placement. The sockets
# and the SD card live in LocalSendReceiver.cpp and are not built here.
#
#   host-tests/localsend/run.sh
#
# The core parses JSON with ArduinoJson (header-only, the same version the
# firmware links), found in PlatformIO's libdeps for this tree or, failing
# that, ARDUINOJSON_SRC. With neither it SKIPs rather than passing vacuously.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-localsend-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

AJ="${ARDUINOJSON_SRC:-}"
if [ -z "$AJ" ]; then
  for d in ../../.pio/libdeps/*/ArduinoJson/src; do
    [ -f "$d/ArduinoJson.h" ] && AJ="$d" && break
  done
fi
if [ -z "$AJ" ] || [ ! -f "$AJ/ArduinoJson.h" ]; then
  if [ -n "${CI:-}" ]; then
    echo "FAIL localsend: ArduinoJson not found and this is CI: the suite must run here"
    exit 1
  fi
  echo "SKIP localsend: ArduinoJson not found (build once with pio, or set ARDUINOJSON_SRC; in CI it is a failure)"
  exit 0
fi

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  -isystem "$AJ" \
  ../../src/apps_local/localsend/LocalSendCore.cpp \
  test_core.cpp -o "$BUILD_DIR/test_core"
"$BUILD_DIR/test_core"
