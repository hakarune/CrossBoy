#!/bin/sh
# Builds and runs the Bible reader's tests: the KJV table, .conf parsing, the
# markup stripping, and reading RawText, RawText4, zText and zText4 modules the
# test writes itself. Freestanding C++17; miniz (vendored) compresses and
# inflates the test modules.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-bible-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/bible
MINIZ=../../lib/miniz/third_party
"${CC:-cc}" -O2 -w -DMINIZ_NO_STDIO -DMINIZ_NO_TIME -DMINIZ_NO_ARCHIVE_APIS -c $MINIZ/miniz.c -o "$BUILD_DIR/miniz.o"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Wno-unused-function -O2 -I$SRC -I$MINIZ -DMINIZ_NO_STDIO -DMINIZ_NO_TIME \
  -DMINIZ_NO_ARCHIVE_APIS $SRC/BibleCanon.cpp $SRC/BibleModule.cpp $SRC/BibleText.cpp test_bible.cpp \
  "$BUILD_DIR/miniz.o" -o "$BUILD_DIR/test_bible"
"$BUILD_DIR/test_bible"
