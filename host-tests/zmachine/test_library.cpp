// The story shelf's filename filter, its ordering and the stem used for saves.

#include <cstdio>
#include <cstring>

#include "ZMachineLibrary.h"

namespace {

int checks = 0;
int failures = 0;

#define CHECK(condition)                                               \
  do {                                                                 \
    ++checks;                                                          \
    if (!(condition)) {                                                \
      ++failures;                                                      \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); \
    }                                                                  \
  } while (0)

void testNames() {
  CHECK(zmachine::isStoryFilename("zork1.z3"));
  CHECK(zmachine::isStoryFilename("ZORK1.Z5"));
  CHECK(zmachine::isStoryFilename("adventure.z8"));
  CHECK(zmachine::isStoryFilename("story.dat"));
  CHECK(zmachine::isStoryFilename("STORY.DAT"));
  CHECK(!zmachine::isStoryFilename("zork1.z4"));
  CHECK(!zmachine::isStoryFilename("zork1.txt"));
  CHECK(!zmachine::isStoryFilename("zork1"));
  CHECK(!zmachine::isStoryFilename(".dat"));
  CHECK(!zmachine::isStoryFilename(nullptr));
}

void testShelf() {
  zmachine::Library library;
  CHECK(zmachine::addStory(library, "Zork.z3", true, false));
  CHECK(zmachine::addStory(library, "adventure.z5", false, true));
  CHECK(zmachine::addStory(library, "Bureaucracy.dat", false, false));
  CHECK(!zmachine::addStory(library, "notes.txt", false, false));
  CHECK(library.count == 3);
  zmachine::sortByName(library);
  CHECK(std::strcmp(library.stories[0].name, "adventure.z5") == 0);
  CHECK(std::strcmp(library.stories[1].name, "Bureaucracy.dat") == 0);
  CHECK(std::strcmp(library.stories[2].name, "Zork.z3") == 0);
  CHECK(library.stories[2].hasSave);
  CHECK(library.stories[0].hasAutoSave);

  zmachine::Library full;
  char name[zmachine::kMaxStoryName + 8];
  for (int i = 0; i < zmachine::kMaxStories; ++i) {
    std::snprintf(name, sizeof(name), "story%02d.z3", i);
    CHECK(zmachine::addStory(full, name, false, false));
  }
  CHECK(!zmachine::addStory(full, "overflow.z3", false, false));
  CHECK(full.count == zmachine::kMaxStories);

  char stem[32];
  zmachine::stemOf("Zork One.z3", stem, sizeof(stem));
  CHECK(std::strcmp(stem, "Zork One") == 0);
  zmachine::stemOf(".hidden", stem, sizeof(stem));
  CHECK(std::strcmp(stem, ".hidden") == 0);
  zmachine::stemOf("a.b.z5", stem, sizeof(stem));
  CHECK(std::strcmp(stem, "a.b") == 0);
  zmachine::stemOf(nullptr, stem, sizeof(stem));
  CHECK(stem[0] == '\0');
}

}  // namespace

int main() {
  testNames();
  testShelf();
  std::printf("zmachine library: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
