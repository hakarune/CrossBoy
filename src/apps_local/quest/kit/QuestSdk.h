#pragma once

// CrossNext's freeink fork has a richer button-focus layer than CrossRetro's
// (Frame::buttonSelected, limitButtonActions, Interactions::buttonFocusRect).
// These give the Quest the same answers from what CrossRetro's SDK does have: an
// interaction is focused when the side buttons moved onto it (StateFocused).

#include <FreeInkUI.h>

namespace questsdk {
namespace fui = freeink::ui;

// The font slot CrossNext reserves for the header clock; the Quest only needs
// it to stay clear of its own slots.
inline constexpr fui::FontId HEADER_CLOCK_FONT = 5;

// Is (action, value) the button the side buttons are on? With nothing focused
// the caller's own default (`selected`) stands, as in CrossNext.
template <typename Frame>
bool buttonSelected(const Frame& frame, fui::ActionId action, int16_t value, bool selected = false) {
  const auto state = frame.stateFor(action, value);
  return (state & fui::StateFocused) != 0 || selected;
}

// CrossNext narrows side-button focus to a confirmation's own buttons.
// CrossRetro's focus walks every interaction, which still reaches them; this is
// accepted as a small difference rather than patching the shared SDK.
template <typename Frame>
void limitButtonActions(Frame&, std::initializer_list<fui::ActionId>) {}

template <typename Interactions>
bool hasButtonFocus(const Interactions& interactions) {
  return interactions.focusedIndex() >= 0;
}

template <typename Interactions>
bool buttonFocusRect(const Interactions& interactions, fui::Rect& rect) {
  const int16_t index = interactions.focusedIndex();
  if (index < 0 || static_cast<size_t>(index) >= interactions.count()) return false;
  rect = interactions.data()[index].rect;
  return true;
}
}  // namespace questsdk
