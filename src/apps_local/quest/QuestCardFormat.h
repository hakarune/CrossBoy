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
  uint32_t offset = 0, bytes = 0;
  const uint8_t* bits = nullptr;
};

// Checks a whole crossretro-art.bin held in `data` and fills `entries` (kEntries
// of them, pointing into `data`). False for a wrong magic or count, a depth
// other than 1 or 2, a byte count that does not match the size, or an entry
// that runs past the end; `entries` is untouched then.
bool parseArt(const uint8_t* data, size_t size, Entry* entries);

// Checks only the fixed header and entry table of a crossretro-art.bin whose
// image bytes stay on the card, validating every entry against fileSize and
// filling metadata (bits stays nullptr). The device streams a picture from the
// card into a small buffer when it draws it.
inline constexpr size_t kArtMagicBytes = 8;
inline constexpr size_t kArtEntryBytes = 16;
inline constexpr size_t kArtTableBytes = kArtMagicBytes + 4 + kEntries * kArtEntryBytes;
bool parseArtIndex(const uint8_t* table, size_t tableSize, uint64_t fileSize, Entry* entries);

}  // namespace questcard

namespace questtext {

// Checks a whole text-<lang>.bin in `data`: magic, the count and ids hash this
// firmware was built with, and every offset inside the blob with a NUL at the
// blob's end. On success `offsets` and `blob` point into `data`.
bool parseText(const uint8_t* data, size_t size, const uint32_t*& offsets, const char*& blob);

// The device streams strings from the card: the header fixes the blob's place
// and size, and the offsets table is checked into RAM.
struct TextHeader {
  uint32_t count = 0, idsHash = 0;
  uint32_t blobOffset = 0, blobSize = 0;
};
inline constexpr size_t kTextHeaderBytes = 16;
bool parseTextHeader(const uint8_t* header, size_t headerSize, uint64_t fileSize, TextHeader& out);
bool parseTextTable(const uint8_t* table, size_t tableSize, uint32_t count, uint32_t blobSize, uint32_t* offsets);

}  // namespace questtext
