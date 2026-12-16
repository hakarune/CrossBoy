#include "QuestCard.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "../AppMemory.h"
#include "QuestActionIcons.h"
#include "QuestText.h"

namespace {

constexpr char kTag[] = "QUEST";
constexpr uint64_t kMaxArtFileBytes = 1024 * 1024;
constexpr uint64_t kMaxTextFileBytes = 1024 * 1024;
constexpr size_t kTextSlotCount = 8;
constexpr size_t kTextSlotBytes = 1536;
constexpr size_t kReadChunk = 64;

bool readExact(HalFile& file, const uint64_t offset, uint8_t* out, const size_t length) {
  if (length == 0) return true;
  if (!file.seek64(offset)) return false;
  size_t done = 0;
  while (done < length) {
    const int got = file.read(out + done, length - done);
    if (got <= 0) return false;
    done += static_cast<size_t>(got);
  }
  return true;
}

bool artOpen = false;
bool artMemoryError = false;
HalFile artFile;
uint8_t* artTable = nullptr;
uint8_t* coverBuffer = nullptr;
size_t coverCapacity = 0;
uint8_t* iconBuffer = nullptr;
size_t iconCapacity = 0;
questcard::Entry entries[questcard::kEntries];
freeink::Icon icons[questcard::kKeepsakeCount];
constexpr freeink::Icon kBlank{0, 0, 0, nullptr};
#define QUEST_ACTION_SLOT(name, index) &questaction::name,
freeink::Icon* const kActionSlots[] = {QUEST_ACTION_ICONS(QUEST_ACTION_SLOT)};
#undef QUEST_ACTION_SLOT
static_assert(sizeof(kActionSlots) / sizeof(kActionSlots[0]) == questcard::kActionCount, "action icons");

void freeArtBuffers() {
  appmem::release(artTable);
  artTable = nullptr;
  appmem::release(coverBuffer);
  coverBuffer = nullptr;
  coverCapacity = 0;
  appmem::release(iconBuffer);
  iconBuffer = nullptr;
  iconCapacity = 0;
}

bool textOpen = false;
bool textMemoryError = false;
HalFile textFile;
uint32_t* textOffsets = nullptr;
uint32_t textBlobOffset = 0;
uint32_t textBlobSize = 0;
uint8_t* textSlots = nullptr;
unsigned textSlotNext = 0;

}  // namespace

namespace questaction {
#define QUEST_DEFINE_ACTION(name, index) freeink::Icon name{0, 0, 0, nullptr};
QUEST_ACTION_ICONS(QUEST_DEFINE_ACTION)
#undef QUEST_DEFINE_ACTION
}  // namespace questaction

namespace questcard {

bool loadArt() {
  if (artOpen) return true;
  artMemoryError = false;
  freeArtBuffers();
  HalFile file;
  if (!Storage.openFileForRead(kTag, kArtPath, file)) return false;
  const uint64_t fileSize = file.fileSize64();
  if (fileSize < kArtTableBytes || fileSize > kMaxArtFileBytes) {
    LOG_ERR(kTag, "%s has an unsupported size (%lu)", kArtPath, static_cast<unsigned long>(fileSize));
    return false;
  }
  auto* table = static_cast<uint8_t*>(appmem::alloc(kArtTableBytes));
  if (table == nullptr) {
    artMemoryError = true;
    LOG_ERR(kTag, "OOM: %s index (%u bytes)", kArtPath, static_cast<unsigned>(kArtTableBytes));
    return false;
  }
  if (!readExact(file, 0, table, kArtTableBytes) || !parseArtIndex(table, kArtTableBytes, fileSize, entries)) {
    appmem::release(table);
    LOG_ERR(kTag, "%s is not a pack this firmware reads", kArtPath);
    return false;
  }

  size_t coverBytes = 0;
  size_t iconBytes = 0;
  for (unsigned i = 0; i < kCoverCount; ++i) {
    const Entry& e = entries[kCovers + i];
    if (e.bpp == 2 && e.w == 176 && e.h == 112) coverBytes = std::max(coverBytes, size_t(e.bytes));
  }
  for (unsigned i = kKeepsakes; i < kEntries; ++i) {
    const Entry& e = entries[i];
    if (e.bpp == 1) iconBytes = std::max(iconBytes, size_t(e.bytes));
  }
  if (coverBytes > 0) {
    coverBuffer = static_cast<uint8_t*>(appmem::alloc(coverBytes));
    if (coverBuffer == nullptr) {
      appmem::release(table);
      artMemoryError = true;
      LOG_ERR(kTag, "OOM: %u-byte cover buffer", static_cast<unsigned>(coverBytes));
      return false;
    }
    coverCapacity = coverBytes;
  }
  if (iconBytes > 0) {
    iconBuffer = static_cast<uint8_t*>(appmem::alloc(iconBytes));
    if (iconBuffer == nullptr) {
      appmem::release(table);
      appmem::release(coverBuffer);
      coverBuffer = nullptr;
      coverCapacity = 0;
      artMemoryError = true;
      LOG_ERR(kTag, "OOM: %u-byte icon buffer", static_cast<unsigned>(iconBytes));
      return false;
    }
    iconCapacity = iconBytes;
  }
  auto iconOf = [](const Entry& e) { return e.bpp == 1 ? freeink::Icon{e.w, e.h, e.opticalY, nullptr} : kBlank; };
  for (unsigned i = 0; i < kKeepsakeCount; ++i) icons[i] = iconOf(entries[kKeepsakes + i]);
  for (unsigned i = 0; i < kActionCount; ++i) *kActionSlots[i] = iconOf(entries[kActions + i]);
  artTable = table;
  artFile = std::move(file);
  artOpen = true;
  return true;
}

void releaseArt() {
  for (auto& icon : icons) icon = kBlank;
  for (auto* slot : kActionSlots) *slot = kBlank;
  artFile.close();
  freeArtBuffers();
  artOpen = false;
  artMemoryError = false;
}

bool artLoaded() { return artOpen; }
bool memoryError() { return artMemoryError; }

const uint8_t* cover(const unsigned index) {
  if (!artOpen || coverBuffer == nullptr || index >= kCoverCount) return nullptr;
  const Entry& e = entries[kCovers + index];
  if (e.bpp != 2 || e.w != 176 || e.h != 112 || e.bytes == 0 || e.bytes > coverCapacity) return nullptr;
  if (!readExact(artFile, e.offset, coverBuffer, e.bytes)) {
    LOG_ERR(kTag, "Could not read cover %u", index);
    return nullptr;
  }
  return coverBuffer;
}

const freeink::Icon& keepsake(const unsigned index) {
  if (!artOpen || index >= kKeepsakeCount) return kBlank;
  const Entry& e = entries[kKeepsakes + index];
  if (e.bpp != 1) return kBlank;
  if (iconBuffer == nullptr || e.bytes == 0 || e.bytes > iconCapacity ||
      !readExact(artFile, e.offset, iconBuffer, e.bytes)) {
    icons[index].bits = nullptr;
    return icons[index];
  }
  icons[index].bits = iconBuffer;
  return icons[index];
}

const freeink::Icon& action(const unsigned index) {
  if (!artOpen || index >= kActionCount) return kBlank;
  const Entry& e = entries[kActions + index];
  if (e.bpp != 1) return kBlank;
  if (iconBuffer == nullptr || e.bytes == 0 || e.bytes > iconCapacity ||
      !readExact(artFile, e.offset, iconBuffer, e.bytes)) {
    kActionSlots[index]->bits = nullptr;
    return *kActionSlots[index];
  }
  kActionSlots[index]->bits = iconBuffer;
  return *kActionSlots[index];
}

}  // namespace questcard

namespace questtext {

namespace {
bool loadFile(const char* tag) {
  char path[96];
  std::snprintf(path, sizeof(path), "%stext-%s.bin", kFolder, tag);
  HalFile file;
  if (!Storage.openFileForRead(kTag, path, file)) return false;
  const uint64_t fileSize = file.fileSize64();
  if (fileSize < kTextHeaderBytes || fileSize > kMaxTextFileBytes) {
    LOG_ERR(kTag, "%s has an unsupported size (%lu)", path, static_cast<unsigned long>(fileSize));
    return false;
  }
  uint8_t header[kTextHeaderBytes];
  if (!readExact(file, 0, header, sizeof(header))) return false;
  TextHeader info;
  if (!parseTextHeader(header, sizeof(header), fileSize, info)) {
    LOG_ERR(kTag, "%s is not a pack this firmware reads", path);
    return false;
  }
  uint8_t last = 0;
  if (!readExact(file, fileSize - 1, &last, 1) || last != '\0') {
    LOG_ERR(kTag, "%s is not terminated", path);
    return false;
  }
  const size_t offsetsBytes = size_t(kCount) * sizeof(uint32_t);
  auto* offsets = static_cast<uint32_t*>(appmem::alloc(offsetsBytes));
  if (offsets == nullptr) {
    textMemoryError = true;
    LOG_ERR(kTag, "OOM: %s offsets (%u bytes)", path, static_cast<unsigned>(offsetsBytes));
    return false;
  }
  if (!readExact(file, kTextHeaderBytes, reinterpret_cast<uint8_t*>(offsets), offsetsBytes) ||
      !parseTextTable(reinterpret_cast<const uint8_t*>(offsets), offsetsBytes, kCount, info.blobSize, offsets)) {
    appmem::release(offsets);
    LOG_ERR(kTag, "%s has an invalid offset table", path);
    return false;
  }
  auto* slots = static_cast<uint8_t*>(appmem::alloc(kTextSlotCount * kTextSlotBytes));
  if (slots == nullptr) {
    appmem::release(offsets);
    textMemoryError = true;
    LOG_ERR(kTag, "OOM: %u-byte string buffers", static_cast<unsigned>(kTextSlotCount * kTextSlotBytes));
    return false;
  }
  textFile = std::move(file);
  textOffsets = offsets;
  textSlots = slots;
  textBlobOffset = info.blobOffset;
  textBlobSize = info.blobSize;
  textSlotNext = 0;
  textOpen = true;
  return true;
}
}  // namespace

bool load() {
  if (textOpen) return true;
  textMemoryError = false;
  const auto language = static_cast<size_t>(I18n::getInstance().getLanguage());
  if (language != 0 && loadFile(LANGUAGE_CODES[language])) return true;
  return loadFile("en");
}

void release() {
  textFile.close();
  appmem::release(textOffsets);
  textOffsets = nullptr;
  appmem::release(textSlots);
  textSlots = nullptr;
  textBlobOffset = 0;
  textBlobSize = 0;
  textSlotNext = 0;
  textOpen = false;
  textMemoryError = false;
}

bool loaded() { return textOpen; }
bool memoryError() { return textMemoryError; }

const char* get(const QStr id) {
  const auto index = static_cast<uint32_t>(id);
  if (!textOpen || textSlots == nullptr || index >= kCount) return "";
  const uint32_t offset = textOffsets[index];
  if (offset >= textBlobSize) return "";
  char* slot = reinterpret_cast<char*>(textSlots +
                                      (textSlotNext++ % kTextSlotCount) * kTextSlotBytes);
  const size_t available = std::min(kTextSlotBytes - 1, size_t(textBlobSize - offset));
  size_t used = 0;
  while (used < available) {
    const size_t chunk = std::min(kReadChunk, available - used);
    if (!readExact(textFile, uint64_t(textBlobOffset) + offset + used, reinterpret_cast<uint8_t*>(slot + used),
                   chunk)) {
      slot[0] = '\0';
      return slot;
    }
    for (size_t i = 0; i < chunk; ++i) {
      if (slot[used + i] == '\0') return slot;
    }
    used += chunk;
  }
  slot[available] = '\0';
  return slot;
}

}  // namespace questtext
