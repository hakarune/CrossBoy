#!/bin/sh
# Builds and runs the Mahjong rules tests: MAHJONG SOLITAIRE's deal and board,
# MAHJONG's hands, claims, scoring and opponents, and MAHJONG over the nearby
# link (two people, one hand replayed on two tables). The cores are
# freestanding C++17: no Arduino, no renderer, no storage.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-mahjong-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/mahjong
FLAGS="-std=c++17 -Wall -Wextra -Werror -O2 -I$SRC"
"${CXX:-c++}" $FLAGS $SRC/MahjongSolitaireCore.cpp test_mahjong_solitaire.cpp -o "$BUILD_DIR/test_mahjong_solitaire"
"$BUILD_DIR/test_mahjong_solitaire"
"${CXX:-c++}" $FLAGS $SRC/MahjongCore.cpp test_mahjong.cpp -o "$BUILD_DIR/test_mahjong"
"$BUILD_DIR/test_mahjong"
"${CXX:-c++}" $FLAGS $SRC/MahjongCore.cpp $SRC/MahjongLink.cpp test_mahjong_link.cpp -o "$BUILD_DIR/test_mahjong_link"
"$BUILD_DIR/test_mahjong_link"
