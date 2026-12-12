#!/bin/sh
# Builds and runs The Intercept's story tests: every reachable branch of the
# generated story graph, and the save codec. InterceptCore and InterceptStory
# are freestanding C++17. Also checks the generated table is not stale.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-intercept-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/intercept
python3 ../../tools_local/intercept/build_story.py --check
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  $SRC/InterceptCore.cpp $SRC/InterceptStory.cpp test_intercept.cpp -o "$BUILD_DIR/test_intercept"
"$BUILD_DIR/test_intercept"
