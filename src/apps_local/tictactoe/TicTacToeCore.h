#pragma once

// Tic-tac-toe, the rules. Freestanding: no renderer, no Activity, no storage.
//
// Three by three, X first, three in a line wins, a full board with no line is a
// draw. The whole game is small enough that nothing here needs to be clever.
//
// Cells are a FLAT array indexed `row * kSide + column`, row 0 at the TOP, which
// is the order the screen draws them. Connect Four stores its board
// bottom-up because gravity works that way and the screen flips it; there is no
// gravity here, so the rules and the screen agree and there is no flip to get
// wrong.
//
// The eight lines are a TABLE rather than a direction scan. On a 3x3 board a
// scan costs more code than the table it replaces, and the table makes
// `winningLine` able to hand back exactly the three cells that won -- which is
// what the result screen marks, so the marked cells are the winning cells by
// construction rather than by a second opinion.

#include <cstdint>

namespace tictactoe {

constexpr int kSide = 3;
constexpr int kCells = kSide * kSide;
// Three in a line. The length of a line and the side of the board are the same
// number here, and they are named separately because they mean different things:
// one indexes cells, the other counts a win.
constexpr int kLine = 3;

// The two marks. Named for the glyphs they are DRAWN as, not for "light" and
// "dark" the way the disc games are, because X and O are genuinely different
// shapes at one bit and a tic-tac-toe board of filled and outlined discs would
// be a worse game than the one everybody already knows.
constexpr uint8_t kEmpty = 0;
constexpr uint8_t kCross = 1;
constexpr uint8_t kNought = 2;

constexpr int8_t kNoCell = -1;

enum class Outcome : uint8_t {
  Running,
  CrossWins,
  NoughtWins,
  Draw,
};

// Every line on the board: three rows, three columns, two diagonals.
constexpr int kLineCount = 8;
constexpr int kLines[kLineCount][kLine] = {
    {0, 1, 2}, {3, 4, 5}, {6, 7, 8},  // rows
    {0, 3, 6}, {1, 4, 7}, {2, 5, 8},  // columns
    {0, 4, 8}, {2, 4, 6},             // diagonals
};

struct Game {
  // cell[row * kSide + column], row 0 at the top. kEmpty, kCross or kNought.
  uint8_t cell[kCells];
  // Where the last mark went, so the board can point at it. Nine cells of two
  // glyphs do not say what just changed, and "what did they play" is the first
  // thing a player asks on their turn.
  int8_t lastCell;
  uint8_t turn;
  Outcome outcome;
};

inline uint8_t other(const uint8_t mark) { return mark == kCross ? kNought : kCross; }

inline bool validCell(const int cell) { return cell >= 0 && cell < kCells; }

inline void start(Game& game) {
  for (int i = 0; i < kCells; ++i) game.cell[i] = kEmpty;
  game.lastCell = kNoCell;
  // X always opens. Tic-tac-toe is a draw with perfect play, so who opens
  // decides nothing, and a fixed opener keeps every test and every screenshot
  // recipe replayable.
  game.turn = kCross;
  game.outcome = Outcome::Running;
}

constexpr bool over(const Game& game) { return game.outcome != Outcome::Running; }

inline bool canPlay(const Game& game, const int cell) {
  if (over(game) || !validCell(cell)) return false;
  return game.cell[cell] == kEmpty;
}

// Whether `mark` holds a line, and which one. `out` receives the three cell
// indices when it is not null, and is written only on success -- a caller that
// asks about a mark with no line keeps whatever it passed in.
inline bool winningLine(const Game& game, const uint8_t mark, int* out) {
  for (const auto& line : kLines) {
    if (game.cell[line[0]] != mark) continue;
    if (game.cell[line[1]] != mark || game.cell[line[2]] != mark) continue;
    if (out != nullptr) {
      for (int i = 0; i < kLine; ++i) out[i] = line[i];
    }
    return true;
  }
  return false;
}

inline bool boardFull(const Game& game) {
  for (int i = 0; i < kCells; ++i) {
    if (game.cell[i] == kEmpty) return false;
  }
  return true;
}

inline int markCount(const Game& game) {
  int count = 0;
  for (int i = 0; i < kCells; ++i) {
    if (game.cell[i] != kEmpty) ++count;
  }
  return count;
}

// Play the side to move into `cell`. Returns false and changes nothing when the
// cell is taken, out of range, or the game is already settled, so a caller can
// route a tap straight here.
inline bool play(Game& game, const int cell) {
  if (!canPlay(game, cell)) return false;
  const uint8_t mark = game.turn;
  game.cell[cell] = mark;
  game.lastCell = static_cast<int8_t>(cell);

  // Settle before handing the turn over. A side that has just won does not then
  // wait for the other to move, and `turn` is what "whose move" is read from
  // everywhere else.
  if (winningLine(game, mark, nullptr)) {
    game.outcome = mark == kCross ? Outcome::CrossWins : Outcome::NoughtWins;
    return true;
  }
  if (boardFull(game)) {
    game.outcome = Outcome::Draw;
    return true;
  }
  game.turn = other(mark);
  return true;
}

// Whether a state could have come from real play.
//
// Nothing here arrives over a radio -- tic-tac-toe has no link mode -- so this
// is not a wire check. It is the invariant the tests hold the rules to, and it
// is what a resumed board is measured against before it is drawn: a state the
// rules cannot produce would render, accept taps, and disagree with its own
// outcome field.
inline bool plausible(const Game& game) {
  int crosses = 0;
  int noughts = 0;
  for (int i = 0; i < kCells; ++i) {
    const uint8_t cell = game.cell[i];
    if (cell == kEmpty) continue;
    if (cell != kCross && cell != kNought) return false;
    if (cell == kCross)
      ++crosses;
    else
      ++noughts;
  }
  // X opens, so it is level with O or exactly one ahead.
  if (crosses != noughts && crosses != noughts + 1) return false;
  if (game.turn != kCross && game.turn != kNought) return false;
  // While the game runs, the count says whose move it is.
  if (!over(game) && game.turn != (crosses == noughts ? kCross : kNought)) return false;

  // Both sides holding a line is not a position play can reach: the first line
  // completed ends the game.
  const bool crossLine = winningLine(game, kCross, nullptr);
  const bool noughtLine = winningLine(game, kNought, nullptr);
  if (crossLine && noughtLine) return false;

  // The outcome has to match the board. Without this a full board still marked
  // Running is accepted, and that is not cosmetic: over() is false, no cell
  // accepts a mark, the brain answers kNoCell, and the turn never changes -- a
  // wedged game that repaints nothing and says nothing.
  switch (game.outcome) {
    case Outcome::Running:
      if (crossLine || noughtLine || boardFull(game)) return false;
      break;
    case Outcome::CrossWins:
      if (!crossLine) return false;
      break;
    case Outcome::NoughtWins:
      if (!noughtLine) return false;
      break;
    case Outcome::Draw:
      if (!boardFull(game) || crossLine || noughtLine) return false;
      break;
  }
  // A settled game keeps the turn with whoever settled it.
  if (game.outcome == Outcome::CrossWins && game.turn != kCross) return false;
  if (game.outcome == Outcome::NoughtWins && game.turn != kNought) return false;

  // The last-move field points at a real mark, or at nothing at all. The board
  // reads cell[lastCell] to draw its marker, so a lastCell pointing at an empty
  // cell marks a move that was never played.
  if (game.lastCell == kNoCell) return markCount(game) == 0;
  if (!validCell(game.lastCell)) return false;
  return game.cell[game.lastCell] != kEmpty;
}

}  // namespace tictactoe
