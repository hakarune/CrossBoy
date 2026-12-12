#pragma once

// CrossNext's FreeInk SDK revision has interaction helpers CrossBoy's does not.
// PET calls these stand-ins instead, built from what CrossBoy's SDK offers.
#include <FreeInkUI.h>

namespace petsdk {
namespace fui = freeink::ui;

// CrossNext: Frame::buttonSelected. A control reads as selected when the
// buttons have focused it, or when the screen says it is the current one.
template <typename Frame>
inline bool buttonSelected(const Frame& frame, fui::ActionId action, int16_t value, bool selected = false) {
  return selected || fui::hasState(frame.stateFor(action, value, fui::StateNormal), fui::StateFocused);
}

// CrossNext: Frame::navigationGrid registers a button-focusable grid with no
// action of its own. CrossBoy's interaction buffer refuses action-less entries,
// so a grid is reachable by touch through its cells' own hit rects only.
template <typename Frame>
inline bool navigationGrid(Frame&, fui::Rect, uint8_t, uint8_t) {
  return false;
}

// CrossNext: Interactions::focusPosition, a value that changes when focus moves.
template <typename Interactions>
inline uint32_t focusPosition(const Interactions& interactions) {
  return uint32_t(uint16_t(interactions.focusedIndex() + 1)) << 16;
}

// CrossNext: Interactions::buttonFocusRect, the rect the buttons have focused.
template <typename Interactions>
inline bool buttonFocusRect(const Interactions& interactions, fui::Rect& rect) {
  const int16_t index = interactions.focusedIndex();
  if (index < 0 || size_t(index) >= interactions.count()) return false;
  rect = interactions.data()[index].rect;
  return true;
}

// CrossNext toybox::inkCentred(target, box, style): a one-line box placed so
// the capitals' ink is centred in `box`, whatever the font's leading.
inline fui::Rect inkCentred(const fui::DrawTarget& target, fui::Rect box, fui::TextStyle style) {
  const auto ink = target.inkBounds(style.font, "H", style);
  if (ink.height <= 0) return box;
  box.y = static_cast<int16_t>(box.y + (box.height - ink.height) / 2 - ink.y);
  box.height = target.lineHeight(style.font);
  return box;
}
}  // namespace petsdk
