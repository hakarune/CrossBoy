#pragma once

// The 34 Mahjong tile faces, shared by MAHJONG SOLITAIRE and MAHJONG. Faces are
// drawn from shapes and text rather than stored as art: the dot and bamboo
// suits are their own patterns, the characters carry their number, winds their
// compass letter, and the dragons a mark each. Nothing here costs flash beyond
// the drawing code itself.
//
// The kinds themselves are in MahjongKinds.h.

#include "../ui/ToyboxScreen.h"
#include "MahjongKinds.h"

namespace mahjong {

// A short name for a status line: "5 DOTS", "EAST WIND", "RED DRAGON".
void tileName(uint8_t kind, char* out, int size);

enum class Mark : uint8_t {
  None,
  // The tile the player has picked up: a grey face, which reads at a glance.
  Selected,
  // A hint, or the tile just claimed: a heavy inner frame.
  Ringed,
};

// One tile: its face inside `face`, with the frame. The 3D edge, where wanted,
// is the caller's: it depends on what is stacked around it.
void drawTile(toybox::Screen& screen, const freeink::ui::Rect& face, uint8_t kind, Mark mark = Mark::None);
// A tile seen from the back, for an opponent's hand.
void drawBack(toybox::Screen& screen, const freeink::ui::Rect& face);

}  // namespace mahjong
