#pragma once

// Othello on screen. Freestanding builders over plain models.

#include "../ui/ToyboxScreen.h"
#include "OthelloCore.h"

namespace othelloui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  // The chevron in the header band: the same route out as the Back key.
  ActionBack = 1,
  ActionMenuRow = 2,
  // The whole board, registered as ONE rect. Sixty-four squares do not fit a
  // twenty-four slot table, so the activity maps the tap to a square with
  // squareAt(), the same arithmetic squareRect() draws with.
  ActionBoard = 3,
  ActionAgain = 4,
  ActionDone = 5,
};

enum class View : uint8_t { Menu, Board, HowTo, Result };
// FORK CHANGE (CrossRetro): 2 PLAYERS (pass and play) added.
enum class MenuRow : int { Play = 0, NewGame, TwoPlayers, Colour, Level, HowTo, Count };

struct Model {
  const othello::State* state = nullptr;
  View view = View::Menu;
  // Whether the board is waiting for the player's tap, as opposed to showing
  // the device thinking. Derived by the activity, never stored twice.
  bool awaitingTap = false;
  bool saveFailed = false;
};

fui::Rect boardRect(const fui::DeviceContext& device);
fui::Rect squareRect(const fui::DeviceContext& device, int square);
// The square under a point on the board, or othello::kNoSquare.
int squareAt(const fui::DeviceContext& device, int x, int y);

const char* levelLabel(othello::Level level);
const char* colourLabel(uint8_t colour);
// The result screen's headline, from the player's side of the board.
const char* headline(const othello::State& state);

void build(toybox::Screen& screen, const Model& model);

}  // namespace othelloui
