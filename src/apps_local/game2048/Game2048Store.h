#pragma once

// 2048's save, on the card. Two slots written in turn and a generation
// counter, so a write cut short by sleep or a pulled card leaves the previous
// save readable. The byte layout is the codec's in Game2048Core.

#include "Game2048Core.h"

namespace game2048 {

class Repository {
 public:
  bool load(State& state, uint64_t& best);
  bool save(const State& state, uint64_t best);

 private:
  uint8_t buffer[kSaveBytes]{};
  uint32_t generation = 0;
  int slot = -1;
  bool writable = false;
};

}  // namespace game2048
