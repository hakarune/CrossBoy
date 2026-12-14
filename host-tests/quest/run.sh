#!/bin/sh
# Builds and runs the Reading Quest tests. No device and no PlatformIO.
#
#   host-tests/quest/run.sh
#
# test_card checks the CrossRetro side of the port: the two SD formats the
# firmware reads (tools_local/quest/pack_sd.py writes them) and the adapter
# from CrossRetro's reading sessions to the Quest's totals. The rest are
# CrossNext's own campaign tests (MIT, host-tests/quest-campaign upstream),
# ported with readingstats:: renamed questreading::. They hold the rules,
# balance and save format to what CrossNext shipped. Upstream's
# test_path_gate is not here: CrossNext's runner does not build it either, and
# it no longer matches the campaign it tests.
#
# test_pack.py holds pack_sd.py to the same byte layout test_card builds by
# hand, and checks the generated QuestTextIds.h is current.
set -e
cd "$(dirname "$0")"
# Keyed to this checkout: see host-tests/ui/run.sh.
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-quest-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
QUEST=../../src/apps_local/quest
mkdir -p "$BUILD_DIR"
FLAGS="-std=c++17 -O1 -Wall -Wextra -Werror -Wno-comment -I$QUEST -Istubs -I../../lib/I18n -I../../freeink-sdk/libs/assets/Icons/include"

"${CXX:-c++}" $FLAGS test_card.cpp "$QUEST/QuestCardFormat.cpp" "$QUEST/QuestReadingCore.cpp" -o "$BUILD_DIR/card"
"$BUILD_DIR/card"

CORE="$QUEST/QuestCore.cpp $QUEST/QuestCampaign.cpp $QUEST/QuestStore.cpp $QUEST/QuestReadingCore.cpp"
# Named in full, not as a stem: check.sh fails a test_*.cpp this file never
# names, so a test added to the directory and not to this list is caught.
for t in test_campaign test_balance test_progression test_milestones test_victory_economy \
         test_repeat_hunts test_order test_continuity test_bestiary test_polish; do
  "${CXX:-c++}" $FLAGS "$t.cpp" $CORE -o "$BUILD_DIR/$t"
  # bestiary reads its fixtures by a path from the checkout root.
  (cd ../.. && "$BUILD_DIR/$t")
done

# Windows ships a python3 that only opens the Store, so try it before trusting it.
PY="${PYTHON:-python3}"
"$PY" -c "" >/dev/null 2>&1 || PY=python
"$PY" test_pack.py
