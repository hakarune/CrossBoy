// Checks a copy of CrossNext's /apps/pet-v2 art pack against what PET opens:
// the same header, count, size, index and checksum rules as
// kit/SdBitmapPack.cpp, with the counts taken from PET's own headers. A pack
// that passes here is one PetActivity will not reject as "ART PACK MISSING".
//
// The art is not in this repository. Point PET_ART_DIR at a folder holding
// graphics.bin and the rest (tools_local/pet/fetch_art.py makes one); with no
// PET_ART_DIR the test says so and passes.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/apps_local/pet/PetScreens.h"
#include "../../src/apps_local/pet/PetSleepAnimation.h"

namespace {
// kit/SdBitmapPack.h's limits. That header needs the device HAL, so they are
// copied here; keep them in step.
constexpr uint32_t HEADER_BYTES = 24, PACK_MAX_WIDTH = 280, PACK_MAX_HEIGHT = 512;
uint32_t le16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
uint32_t le32(const uint8_t* p) { return le16(p) | le16(p + 2) << 16; }
uint32_t crc32(uint32_t crc, const uint8_t* data, size_t size) {
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0U);
  }
  return ~crc;
}
int failures = 0;
bool fail(const char* file, const char* why) {
  std::printf("FAIL %s: %s\n", file, why);
  ++failures;
  return false;
}
bool check(const std::string& dir, const char* sdPath, uint32_t expectedCount) {
  const char* name = std::strrchr(sdPath, '/') + 1;
  FILE* f = std::fopen((dir + "/" + name).c_str(), "rb");
  if (!f) return fail(name, "missing");
  std::vector<uint8_t> d;
  uint8_t chunk[65536];
  for (size_t n; (n = std::fread(chunk, 1, sizeof chunk, f)) > 0;) d.insert(d.end(), chunk, chunk + n);
  std::fclose(f);
  if (d.size() < HEADER_BYTES) return fail(name, "short header");
  // PetActivity opens every pack with openGrayscale, which needs CNART003.
  if (std::memcmp(d.data(), "CNART003", 8)) return fail(name, "not a CNART003 grayscale pack");
  const uint32_t count = le32(&d[8]), fileBytes = le32(&d[12]), recordBytes = 16;
  if (count != expectedCount) {
    std::printf("  %s holds %u images, PET expects %u\n", name, unsigned(count), unsigned(expectedCount));
    return fail(name, "image count differs from PET's");
  }
  if (fileBytes != d.size() || fileBytes > 8u * 1024 * 1024 || fileBytes < HEADER_BYTES + count * recordBytes)
    return fail(name, "size does not match its header or exceeds 8 MiB");
  if (crc32(0, &d[HEADER_BYTES], count * recordBytes) != le32(&d[20])) return fail(name, "index checksum");
  uint32_t next = HEADER_BYTES + count * recordBytes;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* r = &d[HEADER_BYTES + i * recordBytes];
    const uint32_t offset = le32(r), w = le16(r + 4), h = le16(r + 6), bytes = le32(r + 8);
    if (!w || w > PACK_MAX_WIDTH || !h || h > PACK_MAX_HEIGHT || bytes != (w * 2 + 7) / 8 * h || offset != next ||
        bytes > fileBytes - offset)
      return fail(name, "bad image record");
    if (crc32(0, &d[offset], bytes) != le32(r + 12)) return fail(name, "image checksum");
    next += bytes;
  }
  if (next != fileBytes) return fail(name, "trailing data");
  std::printf("ok   %-15s %4u images %9u bytes\n", name, unsigned(count), unsigned(fileBytes));
  return true;
}
}  // namespace

int main() {
  const char* dir = std::getenv("PET_ART_DIR");
  if (!dir || !*dir) {
    std::puts("art pack: PET_ART_DIR not set, skipped");
    return 0;
  }
  check(dir, petui::ART_PATH, petui::ART_COUNT);
  check(dir, petui::HOME_ART_PATH, petui::HOME_BACKGROUNDS_COUNT);
  check(dir, petui::HABITAT_ART_PATH, petui::HABITAT_ART_COUNT);
  check(dir, petsleep::ART_PATH, petrest::ART_COUNT);
  check(dir, petui::FAREWELL_ART_PATH, petui::FAREWELL_ART_COUNT);
  check(dir, petui::COLLECTION_ART_PATH, petui::COLLECTION_ART_COUNT);
  return failures ? 1 : 0;
}
