#pragma once

// Tic-tac-toe's navigation, its two modes, and the session tally.
// Freestanding: no renderer, no Activity.

#include <cstdint>

#include "TicTacToeCore.h"

namespace tictactoe {

enum class Screen : uint8_t {
  // The top. Back from here leaves the app, and it is the only screen that does.
  Menu,
  HowTo,
  Board,
  Result,
};

// Where Back goes from `screen`.
//
// Exhaustive switch, no default, so a new screen without a decided Back fails
// the build rather than falling through to something plausible.
constexpr Screen back(const Screen screen) {
  switch (screen) {
    case Screen::Menu:
      // The caller leaves the app; returning Menu keeps this total without
      // inventing a state for "gone".
      return Screen::Menu;
    case Screen::HowTo:
      return Screen::Menu;
    case Screen::Board:
      // Abandoning a board returns to the menu, not out of the app: the first
      // Back means stop playing, the second means leave. This is the rule
      // Connect Four and Checkers already use, and Back meaning two different
      // things depending on depth is how players get lost.
      return Screen::Menu;
    case Screen::Result:
      return Screen::Menu;
  }
  return Screen::Menu;
}

constexpr bool leavesApp(const Screen screen) { return screen == Screen::Menu; }

// Who the other chair holds.
enum class Mode : uint8_t {
  // One player against the brain. The player is X and opens; see the note on
  // `kPlayerMark`.
  Device,
  // Two people and one device, taking turns.
  PassAndPlay,
};

// Which mark the person holding the device plays in Device mode.
//
// Fixed at X rather than offered as a choice. X opens, and against a perfect
// opponent the opener is the only seat that can still force the draw by playing
// well -- handing a new player the second seat against HARD would be a game they
// lose to the first move, with nothing on screen saying why.
constexpr uint8_t kPlayerMark = kCross;
constexpr uint8_t kDeviceMark = kNought;

// Whether the side to move is the one the screen is waiting for a tap from.
// In pass-and-play every turn is a tap; against the device only X's is.
constexpr bool awaitingTap(const Game& game, const Mode mode) {
  if (over(game)) return false;
  return mode == Mode::PassAndPlay || game.turn == kPlayerMark;
}

// The screen a game's own state implies, so the activity never decides it twice.
inline Screen screenFor(const Game& game) { return over(game) ? Screen::Result : Screen::Board; }

// Which cells will accept a mark, as a bitmask over the nine. The cell is the
// tap target, and a target that silently does nothing is the failure Connect
// Four's lip already paid for: a rejected tap must either do something or be
// visibly not a target.
inline uint16_t openCells(const Game& game) {
  uint16_t mask = 0;
  for (int cell = 0; cell < kCells; ++cell) {
    if (canPlay(game, cell)) mask |= static_cast<uint16_t>(1u << cell);
  }
  return mask;
}

// The session's record. Counted per MARK rather than per player, because that
// is the one reading that is true in both modes: in pass-and-play X and O are
// two people, and against the device X is you and O is the brain.
//
// The activity keeps one of these per mode and never adds them together. A draw
// against HARD and a draw against the person opposite are not the same fact, and
// a single tally would quietly claim they were.
struct Tally {
  uint16_t crossWins = 0;
  uint16_t noughtWins = 0;
  uint16_t draws = 0;
};

constexpr int played(const Tally& tally) { return tally.crossWins + tally.noughtWins + tally.draws; }

// Add a settled game. A game still running is not counted, so a caller may hand
// this every board it sees without first asking whether it ended.
constexpr void record(Tally& tally, const Outcome outcome) {
  switch (outcome) {
    case Outcome::Running:
      return;
    case Outcome::CrossWins:
      ++tally.crossWins;
      return;
    case Outcome::NoughtWins:
      ++tally.noughtWins;
      return;
    case Outcome::Draw:
      ++tally.draws;
      return;
  }
}

// What the result screen says, as a mode-aware reading of the outcome.
//
// Freestanding and returning a literal, so the one place the wording is decided
// is also the place a test can ask about it. Against the device the sentence is
// about you; between two people it names the mark, because the device has no
// idea which chair won and guessing would be worse than naming X.
constexpr const char* headline(const Outcome outcome, const Mode mode) {
  if (outcome == Outcome::Draw) return "A DRAW";
  if (mode == Mode::PassAndPlay) return outcome == Outcome::CrossWins ? "X WINS" : "O WINS";
  const bool playerWon = (outcome == Outcome::CrossWins) == (kPlayerMark == kCross);
  return playerWon ? "YOU WIN" : "DEVICE WINS";
}

}  // namespace tictactoe
