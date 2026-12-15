#pragma once
// FORK CHANGE (CrossRetro): the list of art files Reading Quest and PET can
// download from CrossRetro's own GitHub release. Freestanding C++17, no
// Arduino, so host-tests/artpack checks it on a PC.
//
// The release carries art.txt, one line per file:
//
//   <pack> <name> <bytes> <crc32 as 8 hex digits>
//
// for example "pet graphics.bin 1234567 0a1b2c3d". Lines starting with '#' and
// blank lines are skipped. Each file is a release asset named
// "<pack>-<name>". A name ending in ".zip" is an archive: the device unpacks
// it into the pack's folder and deletes it (since art-2, one zip per pack).
// Its entries must be plain safe names too: no folders, so nothing in a zip
// can land anywhere but that folder. Where a pack lands on the card is fixed here, not read from
// the list, so a bad or tampered list can never write outside the two folders.
#include <cstddef>
#include <cstdint>

namespace artpack {

inline constexpr int kMaxFiles = 96;
inline constexpr size_t kMaxName = 48;
inline constexpr size_t kMaxPack = 12;
inline constexpr size_t kMaxListBytes = 8192;

struct File {
  char pack[kMaxPack]{};
  char name[kMaxName]{};
  uint32_t bytes = 0;
  uint32_t crc32 = 0;
};

struct Manifest {
  File files[kMaxFiles];
  int count = 0;
};

// The card folder for a known pack ("quest", "pet"), ending in '/', or
// nullptr for anything else.
const char* folderFor(const char* pack);

// A file name the list may name: letters, digits, '.', '_' and '-', not
// starting with '.', at most kMaxName - 1 characters.
bool safeName(const char* name);

// Parses the list. Unknown packs and unsafe names fail the whole list, as do
// more than kMaxFiles entries or a malformed line; `error` says which line.
bool parse(const char* text, size_t length, Manifest& out, char* error, size_t errorSize);

// Totals for one pack.
int fileCount(const Manifest& manifest, const char* pack);
uint64_t totalBytes(const Manifest& manifest, const char* pack);

// True when the file is a zip the device unpacks rather than keeps.
bool isArchive(const File& file);

// "<pack>-<name>", the asset's name in the release. False when it does not fit.
bool assetName(const File& file, char* out, size_t outSize);

// Standard CRC-32 (zlib's), continued from `crc` (start at 0).
uint32_t crc32(uint32_t crc, const uint8_t* data, size_t length);

// "28.4 MB" or "940 KB".
void formatBytes(uint64_t bytes, char* out, size_t outSize);

}  // namespace artpack
