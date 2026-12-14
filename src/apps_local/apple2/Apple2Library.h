#pragma once

// What is in /Games/Apple2 on the card: disk images, the player's own ROM
// dumps, and the save states beside the disks. Written for CrossRetro
// (GPL-3.0-or-later). Pure name and size logic; the activity does the reading.
//
// The ROMs are found by SIZE, not by name, because every dump tool names them
// differently: any .rom file of 12KB or 16KB is the Applesoft/Monitor ROM, and
// any .rom file of 256 bytes is the Disk II boot PROM.

#include <cstddef>
#include <cstdint>

#include "DiskII.h"

namespace apple2 {
namespace library {

inline constexpr char kDir[] = "/Games/Apple2";
constexpr int kMaxDisks = 64;
constexpr size_t kMaxName = 64;
constexpr size_t kMaxPath = 160;

struct Disk {
  char name[kMaxName + 1];
  bool hasState;
};

struct Library {
  Disk disks[kMaxDisks];
  int count = 0;
};

enum class RomKind : uint8_t { None, Main, Disk };

// .dsk .do .po .nib, any case.
bool isDiskFilename(const char* name);
bool isRomFilename(const char* name);
RomKind romKindForSize(size_t size);

// The ordering a file's sectors are in, from its name and size. A .dsk is DOS
// order, which is what nearly every .dsk is; .po is ProDOS order; a .nib must
// be exactly the nibble size. DiskFormat::None for a size that cannot be one.
DiskFormat formatFor(const char* name, size_t size);

// "/Games/Apple2/OREGON.dsk" -> "/Games/Apple2/OREGON.a2s". False if it does
// not fit.
bool statePathFor(const char* diskPath, char* out, size_t outSize);

// Appends a disk (truncating nothing: a name too long is skipped).
bool add(Library& library, const char* name, bool hasState);
// Case-insensitive, so "aztec.dsk" sits beside "AZTEC2.DSK".
void sortByName(Library& library);

}  // namespace library
}  // namespace apple2
