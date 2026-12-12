#pragma once

// 2048 on screen. Freestanding builders over plain models, so host-tests/ui
// can build every screen against a fake target and ask what is tappable.

#include "../ui/ToyboxScreen.h"
#include "Game2048Core.h"

namespace g2048ui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  // The chevron in the header band: the same route out as the Back key.
  ActionBack = 1,
  ActionMenuRow = 2,
  // A direction button. The Direction rides in the value.
  ActionMove = 3,
  ActionNewGame = 4,
  ActionKeepPlaying = 5,
  ActionMenu = 6,
  ActionConfirmNew = 7,
};

enum class View : uint8_t { Menu, Board, HowTo, Confirm, Result };
enum class MenuRow : int { Continue = 0, NewGame, HowTo, Count };

struct Model {
  const game2048::State* state = nullptr;
  uint64_t best = 0;
  View view = View::Menu;
  game2048::Result result = game2048::Result::None;
  bool saveFailed = false;
};

// The board's square, as a pure function of the device. Shared by the drawing
// and by the activity's swipe test, so a swipe that starts on the board is the
// one the eye sees.
fui::Rect boardRect(const fui::DeviceContext& device);
// A direction button's rect, for the drawing and the tests alike.
fui::Rect moveRect(const fui::DeviceContext& device, game2048::Direction direction);

void build(toybox::Screen& screen, const Model& model);

}  // namespace g2048ui
