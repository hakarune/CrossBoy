#!/bin/sh
# Builds and runs the Flashcards tests. FlashCore and AnkiSqlite are
# freestanding C++17; the deck they write is read back with Study's own
# StudyDeck, so what the importer writes is checked against what Study reads.
#
#   host-tests/flashcards/run.sh
#
# make_fixture.py writes a small Anki collection with Python's sqlite3, so the
# SQLite reader is tested against files real SQLite produced, overflow pages
# and interior pages included.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-flashcards-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local
"${PYTHON:-python3}" make_fixture.py "$BUILD_DIR/collection.anki2"
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I../../lib/Epub \
  $SRC/flashcards/FlashCore.cpp $SRC/flashcards/AnkiSqlite.cpp \
  $SRC/study/StudyDeck.cpp $SRC/study/StudyFsrs.cpp $SRC/study/StudyScheduler.cpp \
  ../../lib/Epub/Epub/htmlEntities.cpp \
  test_flashcards.cpp -o "$BUILD_DIR/test_flashcards"
"$BUILD_DIR/test_flashcards" "$BUILD_DIR/collection.anki2"
