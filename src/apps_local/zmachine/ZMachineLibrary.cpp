#include "ZMachineLibrary.h"

#include <cstring>

namespace zmachine {

namespace {

char lowerAscii(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

int compareNames(const char* a, const char* b) {
  while (*a != '\0' && *b != '\0') {
    const char ca = lowerAscii(*a);
    const char cb = lowerAscii(*b);
    if (ca != cb) return ca < cb ? -1 : 1;
    ++a;
    ++b;
  }
  if (*a == *b) return 0;
  return *a == '\0' ? -1 : 1;
}

bool extensionIs(const char* extension, const char* wanted) {
  for (int i = 0; i < 4; ++i) {
    const char a = lowerAscii(extension[i]);
    const char b = wanted[i];
    if (a != b) return false;
    if (a == '\0') return true;
  }
  return true;
}

}  // namespace

bool isStoryFilename(const char* filename) {
  if (filename == nullptr) return false;
  const char* extension = std::strrchr(filename, '.');
  if (extension == nullptr || extension == filename) return false;
  return extensionIs(extension, ".z3") || extensionIs(extension, ".z5") || extensionIs(extension, ".z8") ||
         extensionIs(extension, ".dat");
}

bool addStory(Library& library, const char* filename, const bool hasSave, const bool hasAutoSave) {
  if (!isStoryFilename(filename) || library.count >= kMaxStories) return false;
  const size_t length = std::strlen(filename);
  if (length == 0 || length > kMaxStoryName) return false;
  StoryEntry& entry = library.stories[library.count];
  std::memcpy(entry.name, filename, length + 1);
  entry.hasSave = hasSave;
  entry.hasAutoSave = hasAutoSave;
  ++library.count;
  return true;
}

void sortByName(Library& library) {
  for (int i = 1; i < library.count; ++i) {
    StoryEntry value = library.stories[i];
    int j = i - 1;
    while (j >= 0 && compareNames(library.stories[j].name, value.name) > 0) {
      library.stories[j + 1] = library.stories[j];
      --j;
    }
    library.stories[j + 1] = value;
  }
}

void stemOf(const char* filename, char* out, const size_t outCapacity) {
  if (out == nullptr || outCapacity == 0) return;
  out[0] = '\0';
  if (filename == nullptr) return;
  const size_t length = std::strlen(filename);
  size_t end = length;
  for (size_t i = 0; i < length; ++i) {
    if (filename[i] == '.') end = i;
  }
  if (end == 0) end = length;  // a dotfile keeps its name
  const size_t room = outCapacity - 1 < end ? outCapacity - 1 : end;
  for (size_t i = 0; i < room; ++i) out[i] = filename[i];
  out[room] = '\0';
}

}  // namespace zmachine
