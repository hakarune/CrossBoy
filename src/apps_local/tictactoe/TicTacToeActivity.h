#pragma once

// Tic-tac-toe on the device. The thin layer: renderer, input, shelf.
//
// Derives from Activity rather than linkplay::LinkActivity, because this game
// has no two-device mode. Its second player sits in the same room and taps the
// same panel, which is what "pass and play" means and is the whole reason it
// needs no radio.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "TicTacToeBrain.h"
#include "TicTacToeCore.h"
#include "TicTacToeFlow.h"

class TicTacToeActivity final : public Activity {
 public:
  TicTacToeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("TicTacToe", renderer, mappedInput) {}
  ~TicTacToeActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void beginGame(tictactoe::Mode next);
  void takeDeviceTurn();
  void goTo(tictactoe::Screen next);
  void recordResult();
  // The tally for the mode being played, so a draw against HARD is never added
  // to a draw against the person opposite. See TicTacToeFlow's Tally.
  tictactoe::Tally& tallyFor(tictactoe::Mode which);

  tictactoe::Screen screen = tictactoe::Screen::Menu;
  tictactoe::Game game{};
  tictactoe::Mode mode = tictactoe::Mode::Device;
  // HARD by default. The easy opponent is the one you choose, not the one you
  // get: a device that plays badly until told otherwise reads as a weak game
  // rather than as a setting nobody changed.
  tictactoe::Difficulty difficulty = tictactoe::Difficulty::Hard;
  int howToPage = 0;
  int menuSelected = -1;

  // SESSION state, held in .bss and deliberately not written to the card.
  // PLAN.md asks for a tally "for the session", and that is what this is: the
  // app comes back on its own menu after a sleep with the record cleared, the
  // same as Checkers and Knucklebones come back on theirs. Nothing here is
  // worth a save format and its version.
  tictactoe::Tally deviceTally;
  tictactoe::Tally passTally;
  bool hasHistory = false;
  // The last finished game, as played, for the menu's ornament.
  uint8_t lastCells[tictactoe::kCells] = {};
  int lastLine[tictactoe::kLine] = {-1, -1, -1};
  tictactoe::Mode lastMode = tictactoe::Mode::Device;
  bool resultRecorded = false;

  // The easy opponent's die, held here so it advances across a whole session
  // rather than restarting with each game. Seeded from toybox::seed(), which
  // the simulator pins through CROSSPLAY_SEED so a screenshot recipe can replay
  // a game exactly; see ui/ToyboxSeed.h.
  uint32_t randomState = 0;

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
