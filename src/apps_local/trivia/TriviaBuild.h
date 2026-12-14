#pragma once

// Writing a pack ON THE DEVICE, from questions fetched from Open Trivia DB
// (opentdb.com, CC BY-SA 4.0): the way to get questions that needs no pack
// host at all. Separate from TriviaCore because that file reads without
// touching the heap, and building a pack is a one-off job that may.
//
// Freestanding: no Arduino, so host-tests/trivia writes a pack with this and
// reads it back with the real reader.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace trivia {

struct NewQuestion {
  std::string clue;
  std::string answer;
  std::vector<std::string> wrong;  // the distractors, at most kMaxDistractors
  uint8_t level = 3;               // 1-5
};

// Open Trivia DB with encode=url3986 sends every string percent-encoded,
// which is the one encoding that needs no HTML entity table. "%20" -> " ".
// A malformed escape is kept as written.
std::string percentDecode(std::string_view text);

// "easy" / "medium" / "hard" onto this pack's 1-5 levels (2 / 3 / 4), so the
// difficulty filter still has a level above and below them for other packs.
uint8_t openTdbLevel(std::string_view difficulty);

// The pack.dat bytes for these questions, in this order. A question whose
// record would not fit the reader's buffer (kMaxRecordBytes), or that has
// more distractors than the format allows, is SKIPPED, never truncated;
// `skipped` (optional) says how many. Empty when nothing fits.
std::string buildPackBytes(const std::vector<NewQuestion>& questions, int* skipped = nullptr);

}  // namespace trivia
