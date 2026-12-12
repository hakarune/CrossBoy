#pragma once

// 2048's rules and save codec, freestanding: no Arduino, no renderer, no
// storage, so host-tests/game2048 can drive every rule on a laptop.
//
// Cells hold EXPONENTS, not values: 0 is empty, 1 is a 2, 11 is 2048. A byte
// per cell, and the merge rule is "equal exponents make exponent + 1".

#include <cstddef>
#include <cstdint>

namespace game2048 {

enum class Direction : uint8_t { Up, Right, Down, Left };

struct State {
  uint8_t cells[16]{};
  uint64_t score = 0;
  uint32_t moves = 0, random = 1;
};

// The exponent of the 2048 tile. Reaching it is a win; play may continue.
constexpr uint8_t kWinExponent = 11;

void start(State& state, uint32_t seed);
// Slides and merges without spawning. True when any cell changed.
bool slide(State& state, Direction direction);
// A full turn: slide, count the move, spawn a new tile. False when the slide
// changed nothing, in which case nothing else happens either.
bool move(State& state, Direction direction);
bool spawn(State& state);
bool canMove(const State& state);
uint8_t highest(const State& state);
uint32_t random(State& state);

enum class Result : uint8_t { None, Won, Lost };
// What a finished move means. The win is reported once per game: `winShown`
// remembers it, so KEEP PLAYING does not bring the same banner back next move.
inline Result afterMove(const State& state, bool& winShown) {
  if (!winShown && highest(state) >= kWinExponent) {
    winShown = true;
    return Result::Won;
  }
  return canMove(state) ? Result::None : Result::Lost;
}

constexpr size_t kSaveBytes = 80;
void encode(const State& state, uint64_t best, uint32_t generation, uint8_t* bytes);
bool decode(const uint8_t* bytes, State& state, uint64_t& best, uint32_t& generation);

}  // namespace game2048
