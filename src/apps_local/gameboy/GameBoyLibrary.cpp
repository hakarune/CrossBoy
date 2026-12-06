#include "GameBoyLibrary.h"

namespace gameboy {

namespace {

size_t length(const char* s) {
  size_t n = 0;
  while (s != nullptr && s[n] != '\0') ++n;
  return n;
}

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// Case-insensitive, then case-sensitive as the tie-break. The second half
// matters: without it two files differing only in case compare equal and the
// sort is not a total order, which on some standard library implementations is
// undefined behaviour and in practice means an unstable list.
int compareNames(const char* a, const char* b) {
  size_t i = 0;
  while (a[i] != '\0' && b[i] != '\0') {
    const char la = lower(a[i]);
    const char lb = lower(b[i]);
    if (la != lb) return la < lb ? -1 : 1;
    ++i;
  }
  if (a[i] != b[i]) return a[i] == '\0' ? -1 : 1;
  i = 0;
  while (a[i] != '\0' && b[i] != '\0') {
    if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    ++i;
  }
  return 0;
}

// Identity, which is NOT compareNames() == 0.
//
// compareNames falls back to a case-SENSITIVE tie-break so it is a total order,
// and that tie-break makes "ZELDA.gb" and "zelda.GB" compare as different. On
// FAT they are the same file: the card cannot hold both, so treating them as
// different would let one rescan add the same game twice and would stop a
// remembered name matching after somebody renamed it in a different case.
bool sameName(const char* a, const char* b) {
  if (a == nullptr || b == nullptr) return false;
  size_t i = 0;
  while (a[i] != '\0' && b[i] != '\0') {
    if (lower(a[i]) != lower(b[i])) return false;
    ++i;
  }
  return a[i] == b[i];
}

}  // namespace

bool addRom(Library& library, const char* filename, const bool hasSave) {
  if (filename == nullptr) return false;
  if (library.count >= kMaxRoms) return false;
  if (!isRomFilename(filename)) return false;
  const size_t n = length(filename);
  if (n == 0 || n > kMaxRomName) return false;

  // A card can hold the same game twice under one name only if the filesystem
  // is broken, but a rescan over a library that was not cleared would, so this
  // is cheap insurance against a double entry in the list.
  for (int i = 0; i < library.count; ++i) {
    if (sameName(library.roms[i].name, filename)) return false;
  }

  RomEntry& entry = library.roms[library.count];
  for (size_t i = 0; i < n; ++i) entry.name[i] = filename[i];
  entry.name[n] = '\0';
  entry.colour = isColourRomFilename(filename);
  entry.hasSave = hasSave;
  ++library.count;
  return true;
}

void sortByName(Library& library) {
  // Insertion sort. The list is bounded at kMaxRoms and this runs once per
  // scan, so the simplest correct thing is the right thing; it is also stable,
  // which keeps the order of names that compare equal predictable.
  for (int i = 1; i < library.count; ++i) {
    RomEntry key = library.roms[i];
    int j = i - 1;
    while (j >= 0 && compareNames(library.roms[j].name, key.name) > 0) {
      library.roms[j + 1] = library.roms[j];
      --j;
    }
    library.roms[j + 1] = key;
  }
  // Any index into `roms` taken before the sort is meaningless after it. The
  // caller resolves Continue by NAME afterwards; clearing it here is what makes
  // that an enforced order rather than a convention.
  library.continueIndex = -1;
}

bool resolveContinue(Library& library, const char* lastPlayedName) {
  library.continueIndex = -1;
  if (lastPlayedName == nullptr || lastPlayedName[0] == '\0') return false;
  for (int i = 0; i < library.count; ++i) {
    if (sameName(library.roms[i].name, lastPlayedName)) {
      library.continueIndex = i;
      return true;
    }
  }
  return false;
}

int rowCount(const Library& library) { return library.count + (hasContinueRow(library) ? 1 : 0); }

int romForRow(const Library& library, const int row) {
  if (row < 0 || row >= rowCount(library)) return -1;
  if (!hasContinueRow(library)) return row;
  // Row 0 is Continue and opens the remembered game; every row after it is
  // offset by one. The remembered game is ALSO in the list below, on purpose:
  // hiding it there would make the alphabetical list change membership
  // depending on what was played last, which is worse than showing it twice.
  if (row == 0) return library.continueIndex;
  return row - 1;
}

}  // namespace gameboy
