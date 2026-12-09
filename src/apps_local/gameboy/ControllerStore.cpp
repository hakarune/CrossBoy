#include "ControllerStore.h"

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
#include <HalStorage.h>
#include <Logging.h>
#endif

#include <cstdio>
#include <cstring>

namespace gameboy {

namespace {
constexpr char kMagic[4] = {'G', 'B', 'C', 'T'};
}  // namespace

const ControllerEntry* ControllerStore::find(const char* addr) const {
  if (addr == nullptr || addr[0] == '\0') return nullptr;
  for (size_t i = 0; i < kMaxControllers; ++i) {
    if (std::strcmp(entries_[i].addr, addr) == 0) return &entries_[i];
  }
  return nullptr;
}

ControllerEntry* ControllerStore::find(const char* addr) {
  if (addr == nullptr || addr[0] == '\0') return nullptr;
  for (size_t i = 0; i < kMaxControllers; ++i) {
    if (std::strcmp(entries_[i].addr, addr) == 0) return &entries_[i];
  }
  return nullptr;
}

bool ControllerStore::remember(const char* addr, const char* name, const ControllerMap& map) {
  if (addr == nullptr || addr[0] == '\0') return false;
  ControllerEntry* entry = find(addr);
  if (entry == nullptr) {
    // No silent eviction: which of four controllers a player is willing to
    // forget is their decision, and the Controllers screen says so.
    for (size_t i = 0; i < kMaxControllers && entry == nullptr; ++i) {
      if (!entries_[i].used()) entry = &entries_[i];
    }
    if (entry == nullptr) return false;
    std::snprintf(entry->addr, sizeof(entry->addr), "%s", addr);
  }
  if (name != nullptr && name[0] != '\0') {
    std::snprintf(entry->name, sizeof(entry->name), "%s", name);
  }
  entry->map = map;
  return true;
}

bool ControllerStore::forget(const char* addr) {
  ControllerEntry* entry = find(addr);
  if (entry == nullptr) return false;
  // Keep the used entries packed. at() indexes the array directly and count()
  // counts used entries, so leaving a hole here makes at(0) blank while a
  // surviving pad sits at index 1: auto-reconnect, the Controllers list and
  // FORGET then act on the wrong entry.
  const size_t slot = static_cast<size_t>(entry - entries_);
  for (size_t i = slot; i + 1 < kMaxControllers; ++i) entries_[i] = entries_[i + 1];
  entries_[kMaxControllers - 1] = ControllerEntry{};
  return true;
}

size_t ControllerStore::count() const {
  size_t used = 0;
  for (size_t i = 0; i < kMaxControllers; ++i) {
    if (entries_[i].used()) ++used;
  }
  return used;
}

ControllerMap ControllerStore::mapFor(const char* addr, const char* name, bool* stored) const {
  if (stored != nullptr) *stored = false;
  const ControllerEntry* entry = find(addr);
  if (entry != nullptr) {
    if (stored != nullptr) *stored = true;
    return entry->map;
  }
  // An unknown pad falls back to the built-in default for its name, and every
  // pad falls back further to the generic table: playable before the player
  // has taught it anything.
  return defaultMapFor(name != nullptr ? name : "", nullptr);
}

bool ControllerStore::unpack(const uint8_t* bytes, const size_t count, ControllerStore& out) {
  if (bytes == nullptr || count < kHeaderBytes) return false;
  for (size_t i = 0; i < sizeof(kMagic); ++i) {
    if (bytes[i] != static_cast<uint8_t>(kMagic[i])) return false;
  }
  if (bytes[4] != kFormatVersion) return false;
  // A count the file does not hold is a truncated file, refused whole rather
  // than read as far as it goes -- the same rule the settings file keeps.
  if (bytes[5] > kMaxControllers || count < kHeaderBytes + static_cast<size_t>(bytes[5]) * kRecordBytes) return false;

  // Parsed into a local and committed at the end, so a refusal anywhere leaves
  // the caller's store untouched.
  ControllerStore parsed;
  const uint8_t stored = bytes[5];
  for (size_t i = 0; i < stored; ++i) {
    const uint8_t* record = bytes + kHeaderBytes + i * kRecordBytes;
    // A record whose address is empty is blank padding after a forget, not
    // data: skipped, not stored.
    if (record[0] == '\0') continue;
    char addr[kAddrBytes];
    char name[kNameBytes];
    static_assert(sizeof(addr) == kAddrBytes && sizeof(name) == kNameBytes, "record layout");
    std::memcpy(addr, record, sizeof(addr) - 1);
    addr[sizeof(addr) - 1] = '\0';
    std::memcpy(name, record + kAddrBytes, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    ControllerMap map;
    for (size_t b = 0; b < kGbInputs; ++b) {
      const uint8_t bit = record[kAddrBytes + kNameBytes + b];
      map.button[b] = bit;
    }
    if (!parsed.remember(addr, name, map)) return false;
  }
  out = parsed;
  return true;
}

void ControllerStore::pack(uint8_t* bytes) const {
  if (bytes == nullptr) return;
  for (size_t i = 0; i < kFileBytes; ++i) bytes[i] = 0;
  for (size_t i = 0; i < sizeof(kMagic); ++i) bytes[i] = static_cast<uint8_t>(kMagic[i]);
  bytes[4] = kFormatVersion;
  uint8_t stored = 0;
  for (size_t i = 0; i < kMaxControllers; ++i) {
    if (!entries_[i].used()) continue;
    uint8_t* record = bytes + kHeaderBytes + static_cast<size_t>(stored) * kRecordBytes;
    std::memcpy(record, entries_[i].addr, sizeof(entries_[i].addr));
    std::memcpy(record + kAddrBytes, entries_[i].name, sizeof(entries_[i].name));
    for (size_t b = 0; b < kGbInputs; ++b) {
      record[kAddrBytes + kNameBytes + b] = entries_[i].map.button[b];
    }
    ++stored;
  }
  bytes[5] = stored;
}

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)

bool ControllerStore::load() {
  const char* storePath = path();
  if (!Storage.exists(storePath)) return false;

  // HalFile, not a raw FsFile: every SD access in this fork goes through the
  // mutex-wrapping handle (see GameBoySettings.cpp). No explicit close:
  // DESTRUCTOR_CLOSES_FILE=1 closes a local at scope exit.
  HalFile file;
  if (!Storage.openFileForRead("GBCTL", storePath, file)) return false;
  uint8_t bytes[kFileBytes] = {};
  const int count = file.read(bytes, sizeof(bytes));
  if (count <= 0) return false;
  return unpack(bytes, static_cast<size_t>(count), *this);
}

bool ControllerStore::save() const {
  (void)Storage.mkdir("/.crosspoint");
  uint8_t bytes[kFileBytes];
  pack(bytes);

  const char* tempFile = tempPath();
  const char* finalFile = path();

  // Temp file then rename, so power lost mid-write cannot empty the real
  // file: openFileForWrite carries O_TRUNC. GameBoySettings::save() explains
  // the sequence.
  bool written = false;
  {
    HalFile file;
    if (!Storage.openFileForWrite("GBCTL", tempFile, file)) {
      LOG_ERR("GBCTL", "Could not open %s", tempFile);
      return false;
    }
    written = file.write(bytes, sizeof(bytes)) == sizeof(bytes);
    file.flush();
  }
  if (!written) {
    Storage.remove(tempFile);
    LOG_ERR("GBCTL", "Could not write %s", tempFile);
    return false;
  }

  Storage.remove(finalFile);
  if (!Storage.rename(tempFile, finalFile)) {
    LOG_ERR("GBCTL", "Could not promote %s to %s", tempFile, finalFile);
    return false;
  }
  return true;
}

#endif

}  // namespace gameboy
