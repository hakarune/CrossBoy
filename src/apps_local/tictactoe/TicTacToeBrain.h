#pragma once

// The solo opponent, at two strengths. Freestanding.
//
// HARD is a full minimax. Tic-tac-toe is a draw with perfect play, so the
// promise the hard opponent makes is not "it wins" -- it cannot, against anyone
// who also plays well -- it is **it never loses**. That is an exhaustive
// property rather than a spot check, and `host-tests/tictactoe` holds it by
// playing the brain against every legal opponent sequence from both seats.
//
// EASY picks uniformly among the free cells. The plan asks for a random easy
// opponent, and everything else in this fork is deterministic on purpose: a
// brain that rolls its own die cannot be replayed, and every screenshot recipe
// and every test here depends on replaying a game exactly. So the die is
// INJECTED -- `chooseEasy` takes the generator state by reference and advances
// it -- which makes the function pure in its arguments while still being random
// in play. A caller that wants the same game twice passes the same seed twice.

#include <cstdint>

#include "TicTacToeCore.h"

namespace tictactoe {

enum class Difficulty : uint8_t {
  Easy,
  Hard,
};

// Bigger than any positional score, so a scoring mistake cannot make a win look
// worse than a draw.
constexpr int kWinScore = 1000;

// Where a mark is worth most, used only to break ties between moves that score
// the same. Centre, then corners, then edges: the standard ordering, and it
// matters because with perfect play almost every move early on is an equal
// draw, so without a preference the brain would simply fill cell 0 first and
// read as broken rather than as unbeatable.
constexpr int kPlacePreference[kCells] = {1, 0, 1, 0, 2, 0, 1, 0, 1};

// The value of `game` to the side to move, searched to the end of the board.
//
// `side` is the side to move at this node, matching the convention in
// ConnectFourBrain. Alpha-beta is not needed to finish -- the whole tree is
// under a million nodes -- but it takes the search from hundreds of thousands
// of nodes to a few thousand, and this runs on the device between two panel
// repaints.
inline int negamax(Game game, const uint8_t side, const int depth, int alpha, const int beta) {
  if (game.outcome != Outcome::Running) {
    if (game.outcome == Outcome::Draw) return 0;
    const bool sideWon = (game.outcome == Outcome::CrossWins && side == kCross) ||
                         (game.outcome == Outcome::NoughtWins && side == kNought);
    // Deeper wins score lower, so a win now beats the same win two moves later
    // and a loss is postponed as long as it can be. Without the depth term every
    // winning line scores alike and the brain wanders instead of finishing.
    return sideWon ? kWinScore + depth : -(kWinScore + depth);
  }
  // Only reached on a full board, which `play` has already called a draw, so
  // there is no static evaluation to fall back on and none is needed.
  if (depth == 0) return 0;

  int best = -kWinScore * 2;
  for (int cell = 0; cell < kCells; ++cell) {
    if (!canPlay(game, cell)) continue;
    Game next = game;
    play(next, cell);
    const int score = -negamax(next, other(side), depth - 1, -beta, -alpha);
    if (score > best) best = score;
    if (best > alpha) alpha = best;
    if (alpha >= beta) break;
  }
  return best;
}

// The cell perfect play chooses, or kNoCell when there is nothing to play.
//
// Ties break toward the better square and then toward the lower index, never
// toward randomness: see the note on `chooseEasy` for why the die is the easy
// opponent's and is handed in rather than kept here.
inline int chooseHard(const Game& game) {
  if (over(game)) return kNoCell;
  const uint8_t side = game.turn;

  int bestCell = kNoCell;
  int bestScore = 0;
  for (int cell = 0; cell < kCells; ++cell) {
    if (!canPlay(game, cell)) continue;
    Game next = game;
    play(next, cell);
    const int score = -negamax(next, other(side), kCells - 1, -kWinScore * 2, kWinScore * 2);
    const bool better = bestCell == kNoCell || score > bestScore ||
                        (score == bestScore && kPlacePreference[cell] > kPlacePreference[bestCell]);
    if (better) {
      bestCell = cell;
      bestScore = score;
    }
  }
  return bestCell;
}

// xorshift32. Named rather than inlined at the call site because the easy
// opponent's whole claim is that it is replayable from a seed, and that claim is
// about this function.
inline uint32_t nextRandom(uint32_t& state) {
  // A zero state is a fixed point for xorshift, so it would hand back 0 forever
  // and the "random" opponent would play the first free cell every time. Any
  // non-zero constant does; this is the usual one.
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

// A free cell chosen uniformly, or kNoCell when the board is settled or full.
//
// Reservoir-free: the free cells are counted first and then indexed, so the
// distribution is flat over however many there are. Advances `state` exactly
// once per call whenever it had a choice to make, which is what makes a seeded
// replay reproduce the same game.
inline int chooseEasy(const Game& game, uint32_t& state) {
  if (over(game)) return kNoCell;
  int free[kCells];
  int count = 0;
  for (int cell = 0; cell < kCells; ++cell) {
    if (canPlay(game, cell)) free[count++] = cell;
  }
  if (count == 0) return kNoCell;
  return free[nextRandom(state) % static_cast<uint32_t>(count)];
}

// What the chosen difficulty plays. The one door the activity calls, so adding
// a third strength never needs a second branch beside the board.
inline int chooseMove(const Game& game, const Difficulty difficulty, uint32_t& state) {
  return difficulty == Difficulty::Hard ? chooseHard(game) : chooseEasy(game, state);
}

}  // namespace tictactoe
