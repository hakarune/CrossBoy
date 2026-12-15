#pragma once

// What is in /Games/Apple2 on the card: disk images, the player's own ROM
// dumps, and the save states beside the disks. Written for CrossRetro
// (GPL-3.0-or-later). Pure name and size logic; the activity does the reading.
//
// The ROMs are found by SIZE, not by name, because every dump tool names them
// differently: any .rom file of 12KB or 16KB is the Applesoft/Monitor ROM, and
// any .rom file of 256 bytes is a Disk II boot PROM. There were two of those:
// the 16-sector one (DOS 3.3 and ProDOS) and the older 13-sector one (DOS 3.2
// and before). Both may sit on the card; isThirteenSectorProm() tells them
// apart by their code, and the activity boots each disk with the one it needs.

#include <cstddef>
#include <cstdint>

#include "DiskII.h"

namespace apple2 {
namespace library {

inline constexpr char kDir[] = "/Games/Apple2";
// A whole collection fits: about 35 KB, which the app keeps in PSRAM.
constexpr int kMaxDisks = 512;
constexpr size_t kMaxName = 64;
constexpr size_t kMaxPath = 160;
// Folders one level inside kDir that are scanned too, so a collection copied
// in as a folder of its own (/Games/Apple2/My Disks/) is found.
constexpr int kMaxFolders = 16;

struct Disk {
  char name[kMaxName + 1];
  int8_t folder;  // index into Library::folders, or -1 for kDir itself
  bool hasState;
};

struct Library {
  Disk disks[kMaxDisks];
  int count = 0;
  char folders[kMaxFolders][kMaxName + 1] = {};
  int folderCount = 0;
};

enum class RomKind : uint8_t { None, Main, Disk };

// .dsk .do .po .nib .d13, any case.
bool isDiskFilename(const char* name);
bool isRomFilename(const char* name);
RomKind romKindForSize(size_t size);
// True for the 13-sector boot PROM: its address search compares the third
// mark byte with $B5 (CMP #$B5) where the 16-sector one compares with $96.
// A PROM with neither falls back to its name: a "13" in it means 13-sector.
bool isThirteenSectorProm(const uint8_t* rom, size_t size, const char* name);

// The ordering a file's sectors are in, from its name and size. A .dsk is DOS
// order, which is what nearly every .dsk is; .po is ProDOS order; a .nib must
// be exactly the nibble size. A .d13, or a .dsk/.do of the 13-sector size
// (116,480 bytes), is a DOS 3.2 disk. DiskFormat::None for a size that cannot be one.
DiskFormat formatFor(const char* name, size_t size);

// "/Games/Apple2/OREGON.dsk" -> "/Games/Apple2/OREGON.a2s". False if it does
// not fit.
bool statePathFor(const char* diskPath, char* out, size_t outSize);

// Appends a disk (truncating nothing: a name too long is skipped). `folder`
// is what addFolder returned, or -1 for a disk at the top of kDir.
bool add(Library& library, const char* name, bool hasState, int folder = -1);
// Records a subfolder of kDir; its index, or -1 when it cannot be kept.
int addFolder(Library& library, const char* name);
// The disk's full path on the card: kDir[/folder]/name. False if it does not fit.
bool pathFor(const Library& library, int disk, char* out, size_t outSize);
// Case-insensitive, so "aztec.dsk" sits beside "AZTEC2.DSK".
void sortByName(Library& library);

}  // namespace library
}  // namespace apple2
