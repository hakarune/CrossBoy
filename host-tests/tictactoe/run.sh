#!/bin/sh
# Builds and runs the tic-tac-toe rules tests. TicTacToeCore, TicTacToeBrain and
# TicTacToeFlow are freestanding C++17: no Arduino, no renderer, no storage.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-tictactoe-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/tictactoe
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  test_tictactoe.cpp -o "$BUILD_DIR/test_tictactoe"
"$BUILD_DIR/test_tictactoe"
