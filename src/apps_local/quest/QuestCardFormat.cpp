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

bool parseArtIndex(const uint8_t* table, const size_t tableSize, const uint64_t fileSize, Entry* entries) {
  if (!table || !entries || tableSize < kArtTableBytes ||
      std::memcmp(table, "CBQART01", kArtMagicBytes) != 0)
    return false;
  if (u32(table + kMagic) != kEntries) return false;
  const size_t base = kMagic + 4;
  for (unsigned i = 0; i < kEntries; ++i) {
    const uint8_t* e = table + base + i * kEntryBytes;
    const uint16_t w = u16(e), h = u16(e + 2);
    const uint8_t bpp = e[6];
    const uint32_t offset = u32(e + 8), bytes = u32(e + 12);
    if (!w || !h || (bpp != 1 && bpp != 2)) return false;
    const size_t expected = bpp == 1 ? size_t(w + 7) / 8 * h : size_t(w) * h / 4;
    if (bytes != expected || offset > fileSize || bytes > fileSize - offset) return false;
  }
  for (unsigned i = 0; i < kEntries; ++i) {
    const uint8_t* e = table + base + i * kEntryBytes;
    entries[i].w = u16(e);
    entries[i].h = u16(e + 2);
    entries[i].opticalY = int16_t(u16(e + 4));
    entries[i].bpp = e[6];
    entries[i].offset = u32(e + 8);
    entries[i].bytes = u32(e + 12);
    entries[i].bits = nullptr;
  }
  return true;
}

bool parseArt(const uint8_t* data, const size_t size, Entry* entries) {
  if (!data || !entries || size < kMagic + 4 || std::memcmp(data, "CBQART01", kMagic) != 0) return false;
  if (u32(data + kMagic) != kEntries) return false;
  const size_t table = kMagic + 4;
  if (size < table + kEntries * kEntryBytes) return false;
  Entry parsed[kEntries];
  if (!parseArtIndex(data, size, size, parsed)) return false;
  for (unsigned i = 0; i < kEntries; ++i) {
    parsed[i].bits = data + parsed[i].offset;
    entries[i] = parsed[i];
  }
  return true;
}

}  // namespace questcard

namespace questtext {

bool parseTextHeader(const uint8_t* header, const size_t headerSize, const uint64_t fileSize, TextHeader& out) {
  const size_t head = kMagic + 8;
  if (!header || headerSize < head || std::memcmp(header, "CBQTXT01", kMagic) != 0) return false;
  if (u32(header + kMagic) != kCount || u32(header + kMagic + 4) != kIdsHash) return false;
  const uint64_t table = head + uint64_t(kCount) * 4;
  if (fileSize <= table) return false;
  out.count = kCount;
  out.idsHash = kIdsHash;
  out.blobOffset = static_cast<uint32_t>(table);
  out.blobSize = static_cast<uint32_t>(fileSize - table);
  return true;
}

bool parseTextTable(const uint8_t* table, const size_t tableSize, const uint32_t count, const uint32_t blobSize,
                    uint32_t* offsets) {
  if (!table || !offsets || tableSize < size_t(count) * 4) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t offset = u32(table + size_t(i) * 4);
    if (offset >= blobSize) return false;
    offsets[i] = offset;
  }
  return true;
}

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
  const uint8_t* offsetsBytes = data + head;
  for (uint32_t i = 0; i < kCount; ++i)
    if (u32(offsetsBytes + i * 4) >= blobSize) return false;
  offsets = reinterpret_cast<const uint32_t*>(offsetsBytes);
  blob = reinterpret_cast<const char*>(data + table);
  return true;
}

}  // namespace questtext
