#include "QuestCard.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <esp_heap_caps.h>

#include <cstdio>
#include <cstdlib>

#include "QuestActionIcons.h"
#include "QuestText.h"

namespace {

constexpr char kTag[] = "QUEST";

// The whole file in PSRAM, or nullptr. A file that does not fit or does not
// read whole is no file: the activity then shows its install notice.
uint8_t* readWhole(const char* path, size_t& size, const size_t limit) {
  size = 0;
  if (!Storage.exists(path)) return nullptr;
  HalFile file;
  if (!Storage.openFileForRead(kTag, path, file)) return nullptr;
  const size_t length = file.size();
  if (!length || length > limit) {
    file.close();
    return nullptr;
  }
  auto* data = static_cast<uint8_t*>(heap_caps_malloc(length, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!data) {
    file.close();
    LOG_ERR(kTag, "No PSRAM for %s (%u bytes)", path, static_cast<unsigned>(length));
    return nullptr;
  }
  size_t done = 0;
  while (done < length) {
    const int got = file.read(data + done, length - done);
    if (got <= 0) break;
    done += static_cast<size_t>(got);
  }
  file.close();
  if (done != length) {
    heap_caps_free(data);
    return nullptr;
  }
  size = length;
  return data;
}

uint8_t* artData = nullptr;
questcard::Entry entries[questcard::kEntries];
freeink::Icon icons[questcard::kKeepsakeCount];
constexpr freeink::Icon kBlank{0, 0, 0, nullptr};
#define QUEST_ACTION_SLOT(name, index) &questaction::name,
freeink::Icon* const kActionSlots[] = {QUEST_ACTION_ICONS(QUEST_ACTION_SLOT)};
#undef QUEST_ACTION_SLOT
static_assert(sizeof(kActionSlots) / sizeof(kActionSlots[0]) == questcard::kActionCount, "action icons");

uint8_t* textData = nullptr;
const uint32_t* textOffsets = nullptr;
const char* textBlob = nullptr;

}  // namespace

namespace questaction {
#define QUEST_DEFINE_ACTION(name, index) freeink::Icon name{0, 0, 0, nullptr};
QUEST_ACTION_ICONS(QUEST_DEFINE_ACTION)
#undef QUEST_DEFINE_ACTION
}  // namespace questaction

namespace questcard {

bool loadArt() {
  if (artData) return true;
  size_t size = 0;
  uint8_t* data = readWhole(kArtPath, size, 1024 * 1024);
  if (!data) return false;
  if (!parseArt(data, size, entries)) {
    LOG_ERR(kTag, "%s is not a pack this firmware reads", kArtPath);
    heap_caps_free(data);
    return false;
  }
  auto iconOf = [](const Entry& e) { return e.bpp == 1 ? freeink::Icon{e.w, e.h, e.opticalY, e.bits} : kBlank; };
  for (unsigned i = 0; i < kKeepsakeCount; ++i) icons[i] = iconOf(entries[kKeepsakes + i]);
  for (unsigned i = 0; i < kActionCount; ++i) *kActionSlots[i] = iconOf(entries[kActions + i]);
  artData = data;
  return true;
}

void releaseArt() {
  for (auto& icon : icons) icon = kBlank;
  for (auto* slot : kActionSlots) *slot = kBlank;
  heap_caps_free(artData);
  artData = nullptr;
}

bool artLoaded() { return artData != nullptr; }

const uint8_t* cover(const unsigned index) {
  if (!artData || index >= kCoverCount) return nullptr;
  const Entry& e = entries[kCovers + index];
  return e.bpp == 2 && e.w == 176 && e.h == 112 ? e.bits : nullptr;
}

const freeink::Icon& keepsake(const unsigned index) {
  return artData && index < kKeepsakeCount ? icons[index] : kBlank;
}

const freeink::Icon& action(const unsigned index) {
  return artData && index < kActionCount ? *kActionSlots[index] : kBlank;
}

}  // namespace questcard

namespace questtext {

namespace {
bool loadFile(const char* tag) {
  char path[96];
  std::snprintf(path, sizeof(path), "%stext-%s.bin", kFolder, tag);
  size_t size = 0;
  uint8_t* data = readWhole(path, size, 1024 * 1024);
  if (!data) return false;
  const uint32_t* offsets = nullptr;
  const char* blob = nullptr;
  if (!parseText(data, size, offsets, blob)) {
    LOG_ERR(kTag, "%s is not a pack this firmware reads", path);
    heap_caps_free(data);
    return false;
  }
  textData = data;
  textOffsets = offsets;
  textBlob = blob;
  return true;
}
}  // namespace

bool load() {
  if (textData) return true;
  const auto language = static_cast<size_t>(I18n::getInstance().getLanguage());
  if (language != 0 && loadFile(LANGUAGE_CODES[language])) return true;
  return loadFile("en");
}

void release() {
  heap_caps_free(textData);
  textData = nullptr;
  textOffsets = nullptr;
  textBlob = nullptr;
}

bool loaded() { return textData != nullptr; }

const char* get(const QStr id) {
  const auto index = static_cast<uint32_t>(id);
  if (!textData || index >= kCount) return "";
  return textBlob + textOffsets[index];
}

}  // namespace questtext
