#pragma once

// The story shelf: what `/Games/ZMachine/` holds, in the order the list draws
// it. Freestanding: no storage, no renderer. The Activity does the reading.

#include <cstddef>
#include <cstdint>

namespace zmachine {

// Where story files live. The web portal's file manager already reaches
// `/Games/`, so a story can be uploaded from a phone with no new server code.
inline constexpr char kStoryDir[] = "/Games/ZMachine";
constexpr int kMaxStories = 64;
constexpr size_t kMaxStoryName = 64;

struct StoryEntry {
  char name[kMaxStoryName + 1] = {};
  bool hasSave = false;
  bool hasAutoSave = false;
};

struct Library {
  StoryEntry stories[kMaxStories];
  int count = 0;
};

// True for .z3, .z5, .z8 and .dat, case-insensitively. `.dat` is what some
// Infocom releases call a V3 or V5 story; the header decides which version it
// really is when it is loaded.
bool isStoryFilename(const char* filename);

// Add a filename if it is a story this app will offer. Returns false when it is
// not, or when the library is full, so the caller can keep walking a directory
// without deciding anything itself.
bool addStory(Library& library, const char* filename, bool hasSave, bool hasAutoSave);

// Sort by name, case-insensitively. A directory walk arrives in whatever order
// the card's FAT holds.
void sortByName(Library& library);

// The name without its last extension, for the title row and the save paths.
void stemOf(const char* filename, char* out, size_t outCapacity);

}  // namespace zmachine
