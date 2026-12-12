// 2048's rules and save codec. The merge rule is where ports go wrong -- a row
// of four equal tiles must make two, not one -- so it is pinned case by case,
// then thousands of random games check the invariants nothing should break.

#include <cstdio>
#include <cstring>

#include "Game2048Core.h"

using namespace game2048;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

// One row, as exponents, slid left; the other rows stay empty.
void slideRow(const uint8_t in[4], uint8_t out[4], uint64_t* score = nullptr) {
  State s;
  for (int n = 0; n < 4; ++n) s.cells[n] = in[n];
  slide(s, Direction::Left);
  for (int n = 0; n < 4; ++n) out[n] = s.cells[n];
  if (score) *score = s.score;
}

bool same(const uint8_t a[4], const uint8_t b0, const uint8_t b1, const uint8_t b2, const uint8_t b3) {
  return a[0] == b0 && a[1] == b1 && a[2] == b2 && a[3] == b3;
}

void testMergesFollowTheOriginal() {
  uint8_t out[4];
  uint64_t score = 0;
  const uint8_t pair[4] = {1, 1, 0, 0};
  slideRow(pair, out, &score);
  CHECK(same(out, 2, 0, 0, 0));
  CHECK(score == 4);
  // Four equal tiles make two merges, not one tile of four times the value.
  const uint8_t four[4] = {1, 1, 1, 1};
  slideRow(four, out, &score);
  CHECK(same(out, 2, 2, 0, 0));
  CHECK(score == 8);
  // A merged tile does not merge again in the same move.
  const uint8_t chain[4] = {2, 1, 1, 0};
  slideRow(chain, out);
  CHECK(same(out, 2, 2, 0, 0));
  // Merging is from the side slid towards: 2 2 2 left is 4 2.
  const uint8_t three[4] = {1, 1, 1, 0};
  slideRow(three, out);
  CHECK(same(out, 2, 1, 0, 0));
  // Gaps close.
  const uint8_t gaps[4] = {0, 3, 0, 3};
  slideRow(gaps, out);
  CHECK(same(out, 4, 0, 0, 0));
}

void testEveryDirectionIsTheSameRuleRotated() {
  State s;
  s.cells[0] = 1;
  s.cells[12] = 1;  // top-left and bottom-left: one column
  State up = s;
  CHECK(slide(up, Direction::Up));
  CHECK(up.cells[0] == 2 && up.cells[12] == 0);
  State down = s;
  CHECK(slide(down, Direction::Down));
  CHECK(down.cells[12] == 2 && down.cells[0] == 0);
  State right = s;
  CHECK(slide(right, Direction::Right));
  CHECK(right.cells[3] == 1 && right.cells[15] == 1);
  State left = s;
  CHECK(!slide(left, Direction::Left));
}

void testAMoveThatChangesNothingIsNotAMove() {
  State s;
  start(s, 7);
  // Pack the left column with distinct tiles so a left slide does nothing.
  std::memset(s.cells, 0, sizeof(s.cells));
  s.cells[0] = 1;
  s.cells[4] = 2;
  s.cells[8] = 3;
  s.cells[12] = 4;
  const State before = s;
  CHECK(!move(s, Direction::Left));
  CHECK(std::memcmp(before.cells, s.cells, 16) == 0);
  CHECK(s.moves == before.moves);
  CHECK(s.random == before.random);
}

void testStartPlacesTwoSmallTiles() {
  for (uint32_t seed = 1; seed < 200; ++seed) {
    State s;
    start(s, seed);
    int tiles = 0;
    for (uint8_t cell : s.cells) {
      if (cell == 0) continue;
      ++tiles;
      CHECK(cell == 1 || cell == 2);
    }
    CHECK(tiles == 2);
    CHECK(s.score == 0 && s.moves == 0);
  }
}

void testTheEndIsNoMoveAtAll() {
  State s;
  const uint8_t locked[16] = {1, 2, 1, 2, 2, 1, 2, 1, 1, 2, 1, 2, 2, 1, 2, 1};
  std::memcpy(s.cells, locked, 16);
  CHECK(!canMove(s));
  bool shown = true;
  CHECK(afterMove(s, shown) == Result::Lost);
  s.cells[15] = 2;  // now 15 pairs with 14
  CHECK(canMove(s));
}

void testTheWinIsReportedOnce() {
  State s;
  s.cells[5] = kWinExponent;
  bool shown = false;
  CHECK(afterMove(s, shown) == Result::Won);
  CHECK(shown);
  CHECK(afterMove(s, shown) == Result::None);
}

void testRandomGamesKeepTheirInvariants() {
  for (uint32_t seed = 1; seed <= 300; ++seed) {
    State s;
    start(s, seed);
    uint32_t pick = seed * 2654435761u;
    int guard = 0;
    while (canMove(s) && guard++ < 5000) {
      pick = pick * 1103515245u + 12345u;
      const uint64_t before = s.score;
      int sum = 0;
      for (uint8_t cell : s.cells) sum += cell ? (1 << cell) : 0;
      if (move(s, static_cast<Direction>((pick >> 16) % 4))) {
        int after = 0;
        for (uint8_t cell : s.cells) after += cell ? (1 << cell) : 0;
        // A move keeps the board's total and adds the 2 or 4 it spawned.
        CHECK(after - sum == 2 || after - sum == 4);
        CHECK(s.score >= before);
      }
    }
    CHECK(guard < 5000);
    // Round trip through the codec at the end of every game.
    uint8_t bytes[kSaveBytes];
    encode(s, s.score + 5, seed, bytes);
    State back;
    uint64_t best = 0;
    uint32_t generation = 0;
    CHECK(decode(bytes, back, best, generation));
    CHECK(std::memcmp(back.cells, s.cells, 16) == 0);
    CHECK(back.score == s.score && back.moves == s.moves && back.random == s.random);
    CHECK(best == s.score + 5 && generation == seed);
  }
}

void testTheCodecRefusesDamage() {
  State s;
  start(s, 99);
  uint8_t bytes[kSaveBytes];
  encode(s, 10, 3, bytes);
  State back;
  uint64_t best;
  uint32_t generation;
  for (size_t n = 0; n < kSaveBytes; ++n) {
    uint8_t damaged[kSaveBytes];
    std::memcpy(damaged, bytes, kSaveBytes);
    damaged[n] ^= 0x10;
    CHECK(!decode(damaged, back, best, generation));
  }
}

}  // namespace

int main() {
  testMergesFollowTheOriginal();
  testEveryDirectionIsTheSameRuleRotated();
  testAMoveThatChangesNothingIsNotAMove();
  testStartPlacesTwoSmallTiles();
  testTheEndIsNoMoveAtAll();
  testTheWinIsReportedOnce();
  testRandomGamesKeepTheirInvariants();
  testTheCodecRefusesDamage();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
