#pragma once
#include <Icon.h>
// CrossNext compiled these icons in here. CrossRetro reads them from
// crossretro-art.bin: each name is a real object that questcard::loadArt() fills
// and releaseArt() blanks (0x0 draws nothing), so CrossNext's
// `questaction::campaign` and `&questaction::campaign` in constexpr tables work
// unchanged. The second column is the index in QuestCardArtIndex.h.
// clang-format off
#define QUEST_ACTION_ICONS(X) \
  X(campaign, CAMPAIGN) \
  X(missions, MISSIONS) \
  X(equipment, EQUIPMENT) \
  X(shop, SHOP) \
  X(dailyMission, DAILYMISSION) \
  X(weeklyMission, WEEKLYMISSION) \
  X(storyMission, STORYMISSION) \
  X(phase0, PHASE0) \
  X(phase1, PHASE1) \
  X(phase2, PHASE2) \
  X(phase3, PHASE3) \
  X(phase4, PHASE4) \
  X(phase5, PHASE5) \
  X(pathTab, PATHTAB) \
  X(sagaTab, SAGATAB)
// clang-format on
namespace questaction {
#define QUEST_DECLARE_ACTION(name, index) extern freeink::Icon name;
QUEST_ACTION_ICONS(QUEST_DECLARE_ACTION)
#undef QUEST_DECLARE_ACTION
}  // namespace questaction
