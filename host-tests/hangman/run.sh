#!/bin/sh
# Builds and runs the hangman rules and word-file tests. HangmanCore,
# HangmanWords and HangmanFlow are freestanding C++17: no Arduino, no renderer,
# no storage. The card reading lives in the Activity, which is why the parsing
# can be tested here at all.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-hangman-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/hangman
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  test_hangman.cpp $SRC/HangmanWords.cpp -o "$BUILD_DIR/test_hangman"
"$BUILD_DIR/test_hangman"
