#pragma once

// Tic-tac-toe on screen. Freestanding builders over plain models.

#include "../ui/ToyboxScreen.h"
#include "TicTacToeBrain.h"
#include "TicTacToeCore.h"
#include "TicTacToeFlow.h"

namespace tttui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionHowToNext = 2,
  ActionAgain = 3,
  ActionDone = 4,
  // The board. Nine cells against a twenty-four slot interaction buffer, so
  // each one is REGISTERED from the rect that drew it rather than hit-tested by
  // a second piece of arithmetic. That is the rule in docs/building-apps.md,
  // and it is affordable here in a way it is not on Connect Four's forty-two
  // cells or Sudoku's eighty-one. The cell index rides in the action's value.
  ActionCell = 5,
};

enum class MenuRow : int { Play = 0, Difficulty, TwoPlayers, HowTo, Count };

struct MenuModel {
  int selected = -1;
  // The mode the record line belongs to: the one last played, so the front door
  // reports the game you were actually playing rather than always the same half
  // of the app.
  tictactoe::Mode mode = tictactoe::Mode::Device;
  tictactoe::Difficulty difficulty = tictactoe::Difficulty::Hard;
  tictactoe::Tally tally{};
  // The last finished game, for the front door's ornament: nine cells as they
  // were played, and the three flat indices that ended it (-1s on a draw).
  bool hasHistory = false;
  const uint8_t* lastCells = nullptr;
  const int* lastLine = nullptr;
};

struct HowToModel {
  int page = 0;
};

struct BoardModel {
  tictactoe::Game game{};
  // Which cells will take a mark, from the rules rather than recomputed here.
  uint16_t open = 0;
  tictactoe::Mode mode = tictactoe::Mode::Device;
  tictactoe::Difficulty difficulty = tictactoe::Difficulty::Hard;
  // Whether the screen is waiting for a tap, as opposed to showing the brain
  // thinking. Derived by the flow, never stored twice.
  bool awaitingTap = true;
  tictactoe::Tally tally{};
};

struct ResultModel {
  tictactoe::Game game{};
  tictactoe::Outcome outcome = tictactoe::Outcome::Draw;
  tictactoe::Mode mode = tictactoe::Mode::Device;
  // The three cells that ended it, as flat indices, or -1s on a draw. Taken
  // from the rules' own search, so the marked cells ARE the winning cells.
  int line[tictactoe::kLine] = {-1, -1, -1};
  tictactoe::Tally tally{};
};

// A cell's rect, as a pure function of the device.
//
// Pure on purpose, and shared: the board drawing, the result drawing and the
// hit registration all call this, so a tap lands on the square the player is
// looking at by construction rather than by two pieces of arithmetic happening
// to agree. Cell 0 is the TOP-LEFT, matching the rules' own indexing, so there
// is no flip anywhere in this app.
fui::Rect cellRect(const fui::DeviceContext& device, int cell);

// The grid's outer frame, for the border and for nothing else.
fui::Rect gridRect(const fui::DeviceContext& device);

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);

int howToPages();

}  // namespace tttui
