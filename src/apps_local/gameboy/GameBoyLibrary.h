#pragma once

// The ROM shelf: what `/Games/GB/` holds, in the order the list draws it.
// Freestanding: no storage, no renderer. The Activity does the reading.
//
// The ordering is the whole reason this is a module rather than a loop inside
// the Activity. PLAN.md asks for a "Continue" row at the top carrying the
// last-played ROM, and "the last-played game is also somewhere in the
// alphabetical list" is exactly the kind of off-by-one that ships: the same
// game twice, or the Continue row opening its neighbour.

#include <cstddef>
#include <cstdint>

#include "GameBoyRom.h"

namespace gameboy {

// A bound rather than a growing allocation: this is read on a device with one
// framebuffer, and a card with more games than this still plays the first
// kMaxRoms of them.
constexpr int kMaxRoms = 64;
// Where ROMs live. The web portal's file manager already reaches `/Games/`, so
// a ROM can be uploaded from a phone with no new server code. Boot creates it
// (main.cpp) so the folder is there before the app has ever been opened.
inline constexpr char kRomDir[] = "/Games/GB";
// A FAT long name can run to 255, but the list draws the stem and the save
// paths are bounded at kMaxPathLength, so this is the practical ceiling.
constexpr size_t kMaxRomName = 64;

struct RomEntry {
  char name[kMaxRomName + 1] = {};
  bool colour = false;
  // True when a .sav sits beside it, which is what lets the list say which
  // games are in progress without opening any of them.
  bool hasSave = false;
};

struct Library {
  RomEntry roms[kMaxRoms];
  int count = 0;
  // The index in `roms` of the last-played game, or -1. This is resolved by
  // NAME on load rather than stored as an index, for the reason the shelf's own
  // wake-resume gives: an index moves whenever the card gains a file, and a
  // stored index would silently continue a different game.
  int continueIndex = -1;
};

// Add a filename to the library if it is a ROM this app will offer. Returns
// false when it is not, or when the library is full, so the caller can keep
// walking the directory without deciding anything itself.
bool addRom(Library& library, const char* filename, bool hasSave);

// Sort the roms by name, case-insensitively. Called once after the scan: a
// directory walk arrives in whatever order the card's FAT holds, which is
// neither alphabetical nor stable, so a list drawn from it puts the same game
// in a different row on every visit.
void sortByName(Library& library);

// Resolve `continueIndex` from a remembered filename. Returns false and leaves
// it at -1 when the name is not on the card any more, which is the normal case
// after somebody deletes a ROM.
bool resolveContinue(Library& library, const char* lastPlayedName);

// --- what the list draws ---------------------------------------------------
//
// Rows are NOT the same as roms, because the Continue row is a row and not a
// rom. These two functions are the only conversion, so a caller holding one
// while believing the other is a mistake that cannot survive: it is the exact
// shape of bug docs/shelf.md records for its own page arithmetic.

// How many rows the list draws: every rom, plus the Continue row when there is
// one.
int rowCount(const Library& library);

// Whether row 0 is the Continue row.
inline bool hasContinueRow(const Library& library) { return library.continueIndex >= 0; }

// The rom a row opens, or -1. Row 0 is Continue when there is one, and the
// Continue row opens `continueIndex` rather than the first rom.
int romForRow(const Library& library, int row);

}  // namespace gameboy
