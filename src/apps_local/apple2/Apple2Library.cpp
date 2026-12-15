#include "Apple2Library.h"

#include <cstdio>
#include <cstring>

namespace apple2 {
namespace library {

namespace {

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// The extension after the last dot, lower-cased into `out`. Empty if none.
void extensionOf(const char* name, char* out, const size_t outSize) {
  out[0] = '\0';
  if (name == nullptr) return;
  const char* dot = std::strrchr(name, '.');
  if (dot == nullptr || dot == name) return;
  size_t i = 0;
  for (const char* p = dot + 1; *p != '\0' && i + 1 < outSize; ++p) out[i++] = lower(*p);
  out[i] = '\0';
}

int compareNoCase(const char* a, const char* b) {
  for (;; ++a, ++b) {
    const char ca = lower(*a);
    const char cb = lower(*b);
    if (ca != cb) return ca < cb ? -1 : 1;
    if (ca == '\0') return 0;
  }
}

}  // namespace

bool isDiskFilename(const char* name) {
  if (name == nullptr || name[0] == '.') return false;  // macOS ._ files and the like
  char ext[8];
  extensionOf(name, ext, sizeof(ext));
  return std::strcmp(ext, "dsk") == 0 || std::strcmp(ext, "do") == 0 || std::strcmp(ext, "po") == 0 ||
         std::strcmp(ext, "nib") == 0 || std::strcmp(ext, "d13") == 0;
}

bool isRomFilename(const char* name) {
  if (name == nullptr || name[0] == '.') return false;
  char ext[8];
  extensionOf(name, ext, sizeof(ext));
  return std::strcmp(ext, "rom") == 0;
}

RomKind romKindForSize(const size_t size) {
  if (size == 0x3000 || size == 0x4000) return RomKind::Main;
  if (size == 0x100) return RomKind::Disk;
  return RomKind::None;
}

bool isThirteenSectorProm(const uint8_t* rom, const size_t size, const char* name) {
  if (rom == nullptr || size != 0x100) return false;
  bool cmp96 = false;
  bool cmpB5 = false;
  for (size_t i = 0; i + 1 < size; ++i) {
    if (rom[i] != 0xC9) continue;
    cmp96 = cmp96 || rom[i + 1] == 0x96;
    cmpB5 = cmpB5 || rom[i + 1] == 0xB5;
  }
  if (cmp96 != cmpB5) return cmpB5;
  return name != nullptr && std::strstr(name, "13") != nullptr;
}

DiskFormat formatFor(const char* name, const size_t size) {
  char ext[8];
  extensionOf(name, ext, sizeof(ext));
  if (std::strcmp(ext, "nib") == 0) return size == DiskII::kNibBytes ? DiskFormat::Nib : DiskFormat::None;
  if (size == DiskII::kImage13Bytes &&
      (std::strcmp(ext, "d13") == 0 || std::strcmp(ext, "dsk") == 0 || std::strcmp(ext, "do") == 0)) {
    return DiskFormat::Thirteen;
  }
  if (size != DiskII::kImageBytes) return DiskFormat::None;
  if (std::strcmp(ext, "po") == 0) return DiskFormat::ProdosOrder;
  if (std::strcmp(ext, "dsk") == 0 || std::strcmp(ext, "do") == 0) return DiskFormat::DosOrder;
  return DiskFormat::None;
}

bool statePathFor(const char* diskPath, char* out, const size_t outSize) {
  if (diskPath == nullptr || out == nullptr || outSize == 0) return false;
  const char* dot = std::strrchr(diskPath, '.');
  const char* slash = std::strrchr(diskPath, '/');
  const size_t stem = (dot != nullptr && (slash == nullptr || dot > slash)) ? static_cast<size_t>(dot - diskPath)
                                                                            : std::strlen(diskPath);
  const int used = std::snprintf(out, outSize, "%.*s.a2s", static_cast<int>(stem), diskPath);
  return used > 0 && static_cast<size_t>(used) < outSize;
}

bool add(Library& library, const char* name, const bool hasState, const int folder) {
  if (name == nullptr || library.count >= kMaxDisks) return false;
  if (folder < -1 || folder >= library.folderCount) return false;
  const size_t len = std::strlen(name);
  if (len == 0 || len > kMaxName) return false;
  Disk& d = library.disks[library.count];
  std::memcpy(d.name, name, len + 1);
  d.folder = static_cast<int8_t>(folder);
  d.hasState = hasState;
  ++library.count;
  return true;
}

int addFolder(Library& library, const char* name) {
  if (name == nullptr || library.folderCount >= kMaxFolders) return -1;
  const size_t len = std::strlen(name);
  if (len == 0 || len > kMaxName) return -1;
  std::memcpy(library.folders[library.folderCount], name, len + 1);
  return library.folderCount++;
}

bool pathFor(const Library& library, const int disk, char* out, const size_t outSize) {
  if (disk < 0 || disk >= library.count) return false;
  const Disk& d = library.disks[disk];
  const int used = d.folder >= 0 ? std::snprintf(out, outSize, "%s/%s/%s", kDir, library.folders[d.folder], d.name)
                                 : std::snprintf(out, outSize, "%s/%s", kDir, d.name);
  return used > 0 && static_cast<size_t>(used) < outSize;
}

void sortByName(Library& library) {
  // Insertion sort, once per visit to the library, and no allocation.
  for (int i = 1; i < library.count; ++i) {
    Disk moving = library.disks[i];
    int j = i - 1;
    while (j >= 0 && compareNoCase(library.disks[j].name, moving.name) > 0) {
      library.disks[j + 1] = library.disks[j];
      --j;
    }
    library.disks[j + 1] = moving;
  }
}

}  // namespace library
}  // namespace apple2
