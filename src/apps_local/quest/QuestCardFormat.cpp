#include "QuestCardFormat.h"

#include <cstring>

namespace {
uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
constexpr size_t kMagic = 8, kEntryBytes = 16;
}  // namespace

namespace questcard {

bool parseArt(const uint8_t* data, const size_t size, Entry* entries) {
  if (!data || size < kMagic + 4 || std::memcmp(data, "CBQART01", kMagic) != 0) return false;
  if (u32(data + kMagic) != kEntries) return false;
  const size_t table = kMagic + 4;
  if (size < table + kEntries * kEntryBytes) return false;
  for (unsigned i = 0; i < kEntries; ++i) {
    const uint8_t* e = data + table + i * kEntryBytes;
    const uint16_t w = u16(e), h = u16(e + 2);
    const uint8_t bpp = e[6];
    const uint32_t offset = u32(e + 8), bytes = u32(e + 12);
    if (!w || !h || (bpp != 1 && bpp != 2)) return false;
    const size_t expected = bpp == 1 ? size_t(w + 7) / 8 * h : size_t(w) * h / 4;
    if (bytes != expected || offset > size || bytes > size - offset) return false;
  }
  for (unsigned i = 0; i < kEntries; ++i) {
    const uint8_t* e = data + table + i * kEntryBytes;
    entries[i].w = u16(e);
    entries[i].h = u16(e + 2);
    entries[i].opticalY = int16_t(u16(e + 4));
    entries[i].bpp = e[6];
    entries[i].bits = data + u32(e + 8);
  }
  return true;
}

}  // namespace questcard

namespace questtext {

bool parseText(const uint8_t* data, const size_t size, const uint32_t*& offsets, const char*& blob) {
  const size_t head = kMagic + 8;
  if (!data || size < head || std::memcmp(data, "CBQTXT01", kMagic) != 0) return false;
  if (u32(data + kMagic) != kCount || u32(data + kMagic + 4) != kIdsHash) return false;
  const size_t table = head + size_t(kCount) * 4;
  if (size <= table || data[size - 1] != '\0') return false;
  const size_t blobSize = size - table;
  // The offset table is read in place, so it must be 4-aligned in memory; the
  // loader hands over a malloc'd buffer and `table` is a multiple of 4.
  if (reinterpret_cast<uintptr_t>(data + head) % alignof(uint32_t) != 0) return false;
  for (uint32_t i = 0; i < kCount; ++i)
    if (u32(data + head + i * 4) >= blobSize) return false;
  offsets = reinterpret_cast<const uint32_t*>(data + head);
  blob = reinterpret_cast<const char*>(data + table);
  return true;
}

}  // namespace questtext
