#pragma once

// The two card formats tools_local/quest/pack_sd.py writes, checked from bytes
// alone so host-tests/quest runs exactly what the device runs. Layouts are in
// docs/apps/reading-quest.md.

#include <Icon.h>

#include <cstddef>
#include <cstdint>

#include "QuestCardArtIndex.h"
#include "QuestTextIds.h"

namespace questcard {

struct Entry {
  uint16_t w = 0, h = 0;
  int16_t opticalY = 0;
  uint8_t bpp = 0;
  const uint8_t* bits = nullptr;
};

// Checks a whole crossretro-art.bin held in `data` and fills `entries` (kEntries
// of them, pointing into `data`). False for a wrong magic or count, a depth
// other than 1 or 2, a byte count that does not match the size, or an entry
// that runs past the end; `entries` is untouched then.
bool parseArt(const uint8_t* data, size_t size, Entry* entries);

}  // namespace questcard

namespace questtext {

// Checks a whole text-<lang>.bin in `data`: magic, the count and ids hash this
// firmware was built with, and every offset inside the blob with a NUL at the
// blob's end. On success `offsets` and `blob` point into `data`.
bool parseText(const uint8_t* data, size_t size, const uint32_t*& offsets, const char*& blob);

}  // namespace questtext
