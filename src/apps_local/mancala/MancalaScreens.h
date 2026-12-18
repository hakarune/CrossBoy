#pragma once

// FORK CHANGE (CrossRetro): Mancala's screens. Freestanding Toybox builders:
// the activity hands over a Model and routes what comes back.
//
// The board is drawn from the seat of `viewer`, and its shape follows the
// space it is given:
//
//   tall (portrait)   your six pits down the left, your store at the bottom;
//                     theirs up the right, their store at the top.
//   wide (landscape)  your pits along the bottom, your store on the right;
//                     theirs along the top, their store on the left.
//
// Either way the seeds go round anticlockwise, the way the rules sow them.
// Each pit shows its count as a number and, up to fifteen, as dots a young
// player can count.

#include "../ui/ToyboxScreen.h"
#include "MancalaCore.h"

namespace mancalaui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionBack = 1,
  ActionMenuRow = 2,
  ActionPit = 3,  // value: the hole number
  ActionAgain = 4,
  ActionDone = 5,
  ActionHowToNext = 6,
};

enum class View : uint8_t { Menu, Board, HowTo, Result };
enum class MenuRow : int { Play = 0, NewGame, TwoPlayers, First, Level, HowTo, Count };

constexpr int kHowToPages = 2;
// The most seeds a pit draws as dots; past this, the number alone.
constexpr int kMaxDots = 15;

struct Model {
  const mancala::State* state = nullptr;
  View view = View::Menu;
  int howToPage = 0;
  // The side whose pits are nearest the player.
  uint8_t viewer = 0;
  bool awaitingTap = false;
  bool saveFailed = false;
};

struct Layout {
  fui::Rect board;
  fui::Rect bar;  // the status pill
};
Layout layoutFor(const fui::DeviceContext& device);

// Where hole `hole` is drawn inside `board` from `viewer`'s seat.
fui::Rect holeRect(const fui::Rect& board, int hole, uint8_t viewer);

const char* levelLabel(mancala::Level level);
// Who the side is, from the player's seat: YOU, THE DEVICE, PLAYER 1 or 2.
const char* sideLabel(const mancala::State& state, uint8_t side);
const char* headline(const mancala::State& state);
const char* statusLabel(const Model& model, char* buffer, int size);

void build(toybox::Screen& screen, const Model& model);

}  // namespace mancalaui
