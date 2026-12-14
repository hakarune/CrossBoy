#pragma once
#include <FreeInkUIIcon.h>

#include "QuestCard.h"
// CrossNext compiled 150 KB of keepsakes in here; CrossRetro reads them from
// crossretro-art.bin.
namespace questkeepsake {
inline void draw(freeink::ui::DrawTarget& target, freeink::ui::Rect r, int id) {
  if (id < 0 || unsigned(id) >= sizeof(questcard::kRequestKeepsake)) return;
  const freeink::Icon& icon = questcard::keepsake(questcard::kRequestKeepsake[id]);
  if (!icon.bits) return;
  target.bitmap(r, freeink::ui::bitmapFromIcon(icon), freeink::ui::BitmapMode::Contain,
                freeink::ui::Paint::solid(freeink::ui::Color::Black));
}
}  // namespace questkeepsake
