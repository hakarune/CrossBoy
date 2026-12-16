#include "ZMachineActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <strings.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <utility>

#include "../../CrossPointSettings.h"
#include "../../activities/util/KeyboardEntryActivity.h"
#include "../AppMemory.h"
#include "../Shelf.h"
#include "../ui/ToyboxMetrics.h"
#include "fontIds.h"

namespace {

constexpr char TAG[] = "ZMACHINE";
constexpr char kLastStoryPath[] = "/.crosspoint/zmachine-last.txt";
constexpr size_t kMaxStoryBytes = 512u * 1024u;
constexpr size_t kPagedSaveOverhead = 20480;
constexpr int kHeaderHeight = 40;
constexpr int kMargin = 8;
// FORK CHANGE (CrossRetro): the story list's PREV / NEXT buttons.
constexpr int kPageButtonHeight = 48;
constexpr int kPageButtonWidth = 132;
constexpr int kPageBarGap = 12;
constexpr int kShortcutHeight = 30;
constexpr int kShortcutGap = 6;
constexpr int kShortcutRows = 2;
constexpr int kTypeHeight = 38;
constexpr int kFooterGap = 8;

const char* const kShortcutLabels[8] = {"LOOK", "INV", "N", "S", "E", "W", "WAIT", "AGAIN"};
const char* const kShortcutCommands[8] = {"look", "inventory", "north", "south", "east", "west", "wait", "again"};

void drawPanelText(GfxRenderer& renderer, const int x, const int y, const char* text, const bool black) {
  renderer.drawText(UI_12_FONT_ID, x, y, text, black, EpdFontFamily::BOLD);
}

}  // namespace

std::unique_ptr<Activity> ZMachineActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<ZMachineActivity>(renderer, mappedInput);
}

ZMachineActivity::~ZMachineActivity() { closeStory(); }

uint32_t ZMachineActivity::size() const { return storyFileSize; }

bool ZMachineActivity::read(const uint32_t offset, uint8_t* out, const size_t length) {
  if (!storyFileOpen || out == nullptr || offset > storyFileSize || length > storyFileSize - offset) return false;
  if (!storyFile.seek64(offset)) return false;
  size_t done = 0;
  while (done < length) {
    const int got = storyFile.read(out + done, length - done);
    if (got <= 0) return false;
    done += static_cast<size_t>(got);
  }
  return true;
}

bool ZMachineActivity::SaveHostImpl::writeSave(const uint8_t* data, const size_t size, const bool automatic) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  const std::string& path = automatic ? autoSavePath : savePath;
  if (path.empty()) return false;
  HalFile file;
  if (!Storage.openFileForWrite(TAG, path, file)) {
    LOG_ERR(TAG, "Unable to open %s for writing", path.c_str());
    return false;
  }
  size_t written = 0;
  while (written < size) {
    const size_t chunk = file.write(data + written, size - written);
    if (chunk == 0) break;
    written += chunk;
  }
  file.flush();
  return written == size;
#else
  (void)data;
  (void)size;
  (void)automatic;
  return false;
#endif
}

bool ZMachineActivity::SaveHostImpl::readSave(uint8_t* data, const size_t capacity, size_t& size,
                                              const bool automatic) {
  size = 0;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  const std::string& path = automatic ? autoSavePath : savePath;
  if (path.empty()) return false;
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file)) return false;
  const uint64_t fileSize = file.fileSize64();
  if (fileSize == 0 || fileSize > capacity) return false;
  size_t offset = 0;
  while (offset < fileSize) {
    const int got = file.read(data + offset, static_cast<size_t>(fileSize) - offset);
    if (got <= 0) return false;
    offset += static_cast<size_t>(got);
  }
  size = offset;
  return true;
#else
  (void)data;
  (void)capacity;
  (void)automatic;
  return false;
#endif
}

void ZMachineActivity::onEnter() {
  Activity::onEnter();
  renderer.setOrientation(GfxRenderer::Portrait);
  screen = Screen::Library;
  ended = false;
  errorText[0] = '\0';
  waitStatus = zmachine::RunStatus::Ok;
  scrollLines = 0;
  wrappedWidth = -1;
  wrappedLength = 0;
  turnsSinceFlash = 0;
  storyLoaded = false;
  machine = nullptr;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  Storage.mkdir(zmachine::kStoryDir);
  scanLibrary();
  char last[zmachine::kMaxStoryName + 1] = {};
  if (loadLastStory(last, sizeof(last))) {
    for (int i = 0; i < library.count; ++i) {
      if (strcasecmp(library.stories[i].name, last) == 0 && library.stories[i].hasAutoSave) {
        openStory(i);
        break;
      }
    }
  }
#endif
  flashOnNextPaint = true;
  requestUpdate();
}

void ZMachineActivity::onExit() {
  saveAuto();
  closeStory();
  renderer.setOrientation(GfxRenderer::Portrait);
  Activity::onExit();
}

void ZMachineActivity::prepareForSleep() { saveAuto(); }

void ZMachineActivity::scanLibrary() {
  library.count = 0;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  auto directory = Storage.open(zmachine::kStoryDir);
  if (directory && directory.isDirectory()) {
    auto name = makeUniqueNoThrow<char[]>(zmachine::kMaxStoryName + 16);
    if (!name) {
      LOG_ERR(TAG, "OOM: library name buffer");
      return;
    }
    for (auto entry = directory.openNextFile(); entry; entry = directory.openNextFile()) {
      if (entry.isDirectory()) continue;
      entry.getName(name.get(), zmachine::kMaxStoryName + 16);
      if (!zmachine::isStoryFilename(name.get())) continue;
      const std::string base = std::string(zmachine::kStoryDir) + "/" + name.get();
      const bool hasSave = Storage.exists((base + ".qzl").c_str());
      const bool hasAutoSave = Storage.exists((base + ".auto.qzl").c_str());
      zmachine::addStory(library, name.get(), hasSave, hasAutoSave);
    }
  }
#endif
  zmachine::sortByName(library);
}

bool ZMachineActivity::loadLastStory(char* out, const size_t outCapacity) {
  if (out == nullptr || outCapacity == 0) return false;
  out[0] = '\0';
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kLastStoryPath)) return false;
  char buffer[zmachine::kMaxStoryName + 8] = {};
  if (Storage.readFileToBuffer(kLastStoryPath, buffer, sizeof(buffer)) == 0) return false;
  size_t length = 0;
  while (buffer[length] != '\0' && buffer[length] != '\r' && buffer[length] != '\n') ++length;
  if (length == 0 || length + 1 > outCapacity) return false;
  std::memcpy(out, buffer, length);
  out[length] = '\0';
  return true;
#else
  return false;
#endif
}

bool ZMachineActivity::rememberLastStory() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (storyName.empty()) return false;
  Storage.mkdir("/.crosspoint");
  return Storage.writeFile(kLastStoryPath, String(storyName.c_str()));
#else
  return false;
#endif
}

void ZMachineActivity::openStory(const int index) {
  if (index < 0 || index >= library.count) return;
  // The render task reads the library, the core and the screen fields. Hold
  // its lock across the swap so a repaint cannot see a half-loaded story.
  RenderLock renderLock;
  closeStory();
  ended = false;
  errorText[0] = '\0';
  waitStatus = zmachine::RunStatus::Ok;
  scrollLines = 0;
  wrappedWidth = -1;
  turnsSinceFlash = 0;

  storyName = library.stories[index].name;
  storyPath = std::string(zmachine::kStoryDir) + "/" + storyName;
  savePath = storyPath + ".qzl";
  autoSavePath = storyPath + ".auto.qzl";
  host.savePath = savePath;
  host.autoSavePath = autoSavePath;

#if !defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  std::snprintf(errorText, sizeof(errorText), "No storage on this build");
  screen = Screen::Game;
  requestUpdate();
  return;
#else
  HalFile file;
  if (!Storage.openFileForRead(TAG, storyPath, file)) {
    std::snprintf(errorText, sizeof(errorText), "Unable to open the story file");
    screen = Screen::Game;
    requestUpdate();
    return;
  }
  const uint64_t fileSize = file.fileSize64();
  if (fileSize < 64 || fileSize > kMaxStoryBytes) {
    std::snprintf(errorText, sizeof(errorText), "Story file is too large or too small");
    screen = Screen::Game;
    requestUpdate();
    return;
  }
  storySize = static_cast<size_t>(fileSize);

  auto fail = [&](const char* message) {
    std::snprintf(errorText, sizeof(errorText), "%s", message);
    closeStory();
    screen = Screen::Game;
    requestUpdate();
  };

  if (!appmem::hasPsram()) {
    storyFile = std::move(file);
    storyFileOpen = true;
    storyFileSize = static_cast<uint32_t>(storySize);
    uint8_t header[64] = {};
    if (!read(0, header, sizeof(header))) {
      fail("The story file could not be read");
      return;
    }
    const size_t staticBase = (static_cast<size_t>(header[0x0E]) << 8) | header[0x0F];
    if (staticBase < 64 || staticBase > storySize) {
      fail("The story header is damaged");
      return;
    }
    dynamicSize = staticBase;
    dynamicBuffer = static_cast<uint8_t*>(appmem::alloc(dynamicSize));
    if (dynamicBuffer == nullptr) {
      std::snprintf(errorText, sizeof(errorText), "Dynamic memory needs %u bytes; not enough on this device",
                    static_cast<unsigned>(staticBase));
      closeStory();
      screen = Screen::Game;
      requestUpdate();
      return;
    }
    storyCache = static_cast<zmachine::StoryPageCache*>(appmem::alloc(sizeof(zmachine::StoryPageCache)));
    if (storyCache == nullptr) {
      fail("Not enough memory for the story");
      return;
    }
    scratchSize = staticBase + kPagedSaveOverhead;
    scratchBuffer = static_cast<uint8_t*>(appmem::alloc(scratchSize));
    if (scratchBuffer == nullptr) {
      fail("Not enough scratch memory for the story");
      return;
    }
    void* memory = appmem::alloc(sizeof(zmachine::Machine));
    if (memory == nullptr) {
      fail("Not enough memory for the interpreter");
      return;
    }
    machine = new (memory) zmachine::Machine();
    if (!machine->loadPaged(this, storyCache, dynamicBuffer, dynamicSize, scratchBuffer, scratchSize, &host)) {
      fail(machine->lastError());
      return;
    }
  } else {
    storyBuffer = static_cast<uint8_t*>(appmem::alloc(storySize));
    if (storyBuffer == nullptr) {
      fail("Not enough memory for the story");
      return;
    }
    size_t offset = 0;
    while (offset < storySize) {
      const size_t chunk = std::min<size_t>(16384, storySize - offset);
      const int got = file.read(storyBuffer + offset, chunk);
      if (got <= 0) break;
      offset += static_cast<size_t>(got);
    }
    if (offset != storySize) {
      fail("The story file could not be read");
      return;
    }

    const size_t staticBase = (static_cast<size_t>(storyBuffer[0x0E]) << 8) | storyBuffer[0x0F];
    if (staticBase < 64 || staticBase > storySize) {
      fail("The story header is damaged");
      return;
    }
    pristineSize = staticBase;
    pristineBuffer = static_cast<uint8_t*>(appmem::alloc(pristineSize));
    scratchSize = staticBase + 65536;
    scratchBuffer = static_cast<uint8_t*>(appmem::alloc(scratchSize));
    if (pristineBuffer == nullptr || scratchBuffer == nullptr) {
      fail("Not enough scratch memory for the story");
      return;
    }

    void* memory = appmem::alloc(sizeof(zmachine::Machine));
    if (memory == nullptr) {
      fail("Not enough memory for the interpreter");
      return;
    }
    machine = new (memory) zmachine::Machine();
    if (!machine->load(storyBuffer, storySize, pristineBuffer, pristineSize, scratchBuffer, scratchSize, &host)) {
      fail(machine->lastError());
      return;
    }
  }
  storyLoaded = true;

  (void)rememberLastStory();
  scanLibrary();  // the badges can change when a save appears beside a story

  bool restored = false;
  if (Storage.exists(autoSavePath.c_str())) {
    restored = machine->autoRestore();
    if (!restored) LOG_INF(TAG, "Autosave beside %s was not usable; starting fresh", storyName.c_str());
  }
  if (!restored) {
    if (appmem::hasPsram()) {
      // autoRestore may have copied part of a rejected image into dynamic
      // memory. Put the original bytes back before load takes its pristine
      // snapshot again.
      if (pristineBuffer != nullptr && storyBuffer != nullptr && pristineSize != 0) {
        std::memcpy(storyBuffer, pristineBuffer, pristineSize);
      }
      if (!machine->load(storyBuffer, storySize, pristineBuffer, pristineSize, scratchBuffer, scratchSize, &host)) {
        fail(machine->lastError());
        return;
      }
    } else if (!machine->loadPaged(this, storyCache, dynamicBuffer, dynamicSize, scratchBuffer, scratchSize, &host)) {
      fail(machine->lastError());
      return;
    }
  }
  screen = Screen::Game;
  runMachine();
  flashOnNextPaint = true;
  requestUpdate();
#endif
}

void ZMachineActivity::closeStory() {
  if (machine != nullptr) {
    machine->~Machine();
    appmem::release(machine);
    machine = nullptr;
  }
  if (storyBuffer != nullptr) {
    appmem::release(storyBuffer);
    storyBuffer = nullptr;
  }
  if (pristineBuffer != nullptr) {
    appmem::release(pristineBuffer);
    pristineBuffer = nullptr;
  }
  if (dynamicBuffer != nullptr) {
    appmem::release(dynamicBuffer);
    dynamicBuffer = nullptr;
  }
  if (storyCache != nullptr) {
    appmem::release(storyCache);
    storyCache = nullptr;
  }
  if (scratchBuffer != nullptr) {
    appmem::release(scratchBuffer);
    scratchBuffer = nullptr;
  }
  if (storyFileOpen) {
    storyFile.close();
    storyFileOpen = false;
  }
  storyFileSize = 0;
  storySize = 0;
  pristineSize = 0;
  dynamicSize = 0;
  scratchSize = 0;
  storyLoaded = false;
  storyName.clear();
  storyPath.clear();
  savePath.clear();
  autoSavePath.clear();
  host.savePath.clear();
  host.autoSavePath.clear();
}

void ZMachineActivity::runMachine() {
  if (machine == nullptr) return;
  handleStatus(machine->run());
}

void ZMachineActivity::handleStatus(const zmachine::RunStatus status) {
  waitStatus = status;
  if (status == zmachine::RunStatus::Error) {
    std::snprintf(errorText, sizeof(errorText), "%s", machine != nullptr ? machine->lastError() : "Interpreter error");
  } else if (status == zmachine::RunStatus::Quit) {
    ended = true;
  } else {
    ended = false;
  }
  scrollLines = 0;
  wrappedWidth = -1;
  wrappedLength = 0;
  if (status == zmachine::RunStatus::NeedLine || status == zmachine::RunStatus::NeedChar) {
    if (++turnsSinceFlash >= 8) {
      turnsSinceFlash = 0;
      flashOnNextPaint = true;
    }
  }
}

void ZMachineActivity::submit(const std::string& command) {
  if (machine == nullptr || ended || errorText[0] != '\0') return;
  if (waitStatus != zmachine::RunStatus::NeedLine) return;
  {
    RenderLock renderLock;
    if (machine == nullptr) return;
    handleStatus(machine->submitLine(command.c_str()));
  }
  requestUpdate();
}

void ZMachineActivity::openKeyboard() {
  if (machine == nullptr || ended || errorText[0] != '\0') return;
  if (waitStatus != zmachine::RunStatus::NeedLine && waitStatus != zmachine::RunStatus::NeedChar) return;
  const bool oneKey = waitStatus == zmachine::RunStatus::NeedChar;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, oneKey ? "PRESS A KEY" : "COMMAND",
                                                           std::string(), oneKey ? 1 : 120, InputType::Text);
  if (!keyboard) {
    LOG_ERR(TAG, "OOM: keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled || machine == nullptr) {
      requestUpdate();
      return;
    }
    const std::string text = std::get<KeyboardResult>(result.data).text;
    {
      RenderLock renderLock;
      if (text.empty()) {
        // OK with nothing typed is the return key, which is what read_char
        // prompts such as "press RETURN" are waiting for.
        if (waitStatus == zmachine::RunStatus::NeedChar) {
          handleStatus(machine->submitChar('\r'));
        }
      } else if (waitStatus == zmachine::RunStatus::NeedChar) {
        handleStatus(machine->submitChar(text[0]));
      } else {
        handleStatus(machine->submitLine(text.c_str()));
      }
    }
    requestUpdate();
  });
}

void ZMachineActivity::saveAuto() {
  if (machine == nullptr || !storyLoaded) return;
  if (ended || errorText[0] != '\0') return;
  if (!machine->autoSave()) LOG_ERR(TAG, "Autosave failed: %s", autoSavePath.c_str());
}

void ZMachineActivity::leaveGame() {
  RenderLock renderLock;
  saveAuto();
  closeStory();
  screen = Screen::Library;
  ended = false;
  errorText[0] = '\0';
  waitStatus = zmachine::RunStatus::Ok;
  scrollLines = 0;
  scanLibrary();
  flashOnNextPaint = true;
  requestUpdate();
}

bool ZMachineActivity::hitRect(const Hit& rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

int ZMachineActivity::libraryRowsPerPage() const { return libraryPageRows > 0 ? libraryPageRows : 8; }

bool ZMachineActivity::storyEndedOrFailed() const { return ended || errorText[0] != '\0'; }

void ZMachineActivity::layoutLibrary(const int screenWidth, const int screenHeight) {
  backRect = Hit{0, 0, 60, kHeaderHeight};
  const int top = toybox::chromeBelow(kHeaderHeight) + 3;
  int bottom = screenHeight - 8;
  int rowHeight = 52;
  int rows = (bottom - top) / rowHeight;
  // FORK CHANGE (CrossRetro): a list longer than one page gives up the bottom
  // of the screen to PREV / NEXT buttons, so a page is visibly not the end.
  prevPageRect = Hit{};
  nextPageRect = Hit{};
  if (rows >= 1 && library.count > rows) {
    const int barTop = bottom - kPageButtonHeight;
    prevPageRect = Hit{kMargin, barTop, kPageButtonWidth, kPageButtonHeight};
    nextPageRect = Hit{screenWidth - kMargin - kPageButtonWidth, barTop, kPageButtonWidth, kPageButtonHeight};
    bottom = barTop - kPageBarGap;
    rows = (bottom - top) / rowHeight;
  }
  if (rows < 1) {
    rowHeight = std::max(24, bottom - top);
    rows = 1;
  }
  libraryRowHeight = rowHeight;
  libraryPageRows = rows;
  libraryFirstRowY = top;
}

void ZMachineActivity::layoutGame(const int screenWidth, const int screenHeight) {
  backRect = Hit{0, 0, 60, kHeaderHeight};
  int top = toybox::chromeBelow(kHeaderHeight);
  if (machine != nullptr) {
    if (machine->version() == 3) {
      top += renderer.getLineHeight(UI_10_FONT_ID) + 8;
    } else {
      const int lines = machine->upperHeight();
      if (lines > 0) {
        top += lines * (renderer.getLineHeight(UI_10_FONT_ID) + 1) + 6;
      }
    }
  }
  transcriptTop = top;

  const int shortcutsHeight = kShortcutRows * kShortcutHeight + (kShortcutRows - 1) * kShortcutGap;
  const int typeY = screenHeight - kFooterGap - kTypeHeight;
  const int shortcutsY = typeY - kShortcutGap - shortcutsHeight;
  transcriptBottom = shortcutsY - 6;

  typeRect = Hit{kMargin, typeY, screenWidth - 2 * kMargin, kTypeHeight};
  const int chipWidth = (screenWidth - 2 * kMargin - 3 * kShortcutGap) / 4;
  for (int row = 0; row < kShortcutRows; ++row) {
    for (int column = 0; column < 4; ++column) {
      const int index = row * 4 + column;
      shortcutRect[index] = Hit{kMargin + column * (chipWidth + kShortcutGap),
                                shortcutsY + row * (kShortcutHeight + kShortcutGap), chipWidth, kShortcutHeight};
    }
  }
  shortcutCount = waitStatus == zmachine::RunStatus::NeedLine ? kShortcutCount : 0;
  const int lineHeight = std::max(1, renderer.getLineHeight(SETTINGS.getReaderFontId()) + 2);
  visibleLines = std::max(1, (transcriptBottom - transcriptTop) / lineHeight);
}

void ZMachineActivity::wrapTranscript(const int width, const int fontId) {
  if (machine == nullptr) {
    wrappedCount = 0;
    wrappedWidth = width;
    wrappedFont = fontId;
    wrappedLength = 0;
    return;
  }
  const char* text = machine->transcript();
  const size_t length = machine->transcriptLength();
  if (wrappedWidth == width && wrappedFont == fontId && wrappedLength == length) return;

  wrappedCount = 0;
  wrappedWidth = width;
  wrappedFont = fontId;
  wrappedLength = length;
  if (length == 0) return;

  auto push = [&](size_t start, size_t end, const bool allowEmpty) {
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\r')) --end;
    if (end <= start && !allowEmpty) return;
    if (wrappedCount >= kWrappedMax) {
      std::memmove(wrapped, wrapped + 1, sizeof(wrapped[0]) * (kWrappedMax - 1));
      --wrappedCount;
    }
    const size_t room = end > start ? (end - start > 0xFFFF ? 0xFFFF : end - start) : 0;
    wrapped[wrappedCount].start = static_cast<uint16_t>(start);
    wrapped[wrappedCount].length = static_cast<uint16_t>(room);
    ++wrappedCount;
  };

  size_t lineStart = 0;
  size_t position = 0;
  char probe[256];
  while (position < length) {
    if (text[position] == '\n') {
      push(lineStart, position, true);
      ++position;
      lineStart = position;
      continue;
    }
    while (position < length && text[position] == ' ') ++position;
    if (position >= length) break;
    const size_t wordStart = position;
    while (position < length && text[position] != ' ' && text[position] != '\n') ++position;
    const size_t wordEnd = position;
    const size_t candidate = std::min<size_t>(wordEnd - lineStart, sizeof(probe) - 1);
    std::memcpy(probe, text + lineStart, candidate);
    probe[candidate] = '\0';
    if (renderer.getTextWidth(fontId, probe) <= width || lineStart == wordStart) {
      continue;
    }
    size_t lineEnd = wordStart;
    while (lineEnd > lineStart && text[lineEnd - 1] == ' ') --lineEnd;
    push(lineStart, lineEnd, false);
    lineStart = wordStart;
  }
  if (lineStart < length) push(lineStart, length, false);
}

void ZMachineActivity::drawHeader(const char* rightLabel) {
  const int width = renderer.getScreenWidth();
  renderer.fillRect(0, 0, width, kHeaderHeight, true);
  drawPanelText(renderer, 8, 11, "<", false);
  renderer.drawText(UI_12_FONT_ID, 30, 12, "TEXT ADVENTURE", false, EpdFontFamily::BOLD);
  if (rightLabel != nullptr && rightLabel[0] != '\0') {
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, rightLabel);
    renderer.drawText(UI_10_FONT_ID, width - kMargin - textWidth, 14, rightLabel, false, EpdFontFamily::REGULAR);
  }
}

void ZMachineActivity::drawLibrary() {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  layoutLibrary(width, height);

  if (library.count > 0) {
    const int lastPage = ((library.count - 1) / libraryPageRows) * libraryPageRows;
    if (libraryTopRow > lastPage) libraryTopRow = lastPage;
  } else {
    libraryTopRow = 0;
  }

  char counter[32] = {};
  if (library.count > libraryPageRows) {
    const int page = libraryTopRow / libraryPageRows + 1;
    const int pages = (library.count + libraryPageRows - 1) / libraryPageRows;
    std::snprintf(counter, sizeof(counter), "%d/%d", page, pages);
  }
  drawHeader(counter);

  if (library.count == 0) {
    renderer.drawCenteredText(UI_12_FONT_ID, height / 2 - 40, "NO STORY FILES", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, height / 2 + 8, "PUT .Z3, .Z5, .Z8 OR .DAT FILES IN", true);
    renderer.drawCenteredText(UI_10_FONT_ID, height / 2 + 30, "/GAMES/ZMACHINE/ ON THE CARD", true);
    return;
  }

  const int top = libraryFirstRowY;
  for (int row = 0; row < libraryPageRows; ++row) {
    const int item = libraryTopRow + row;
    if (item >= library.count) break;
    const int y = top + row * libraryRowHeight;
    if (row > 0) renderer.drawLine(kMargin, y, width - kMargin, y, true);
    // The X4's highlighted row is drawn inverted, as the shelf draws its own.
    const bool highlighted = item == librarySelected;
    if (highlighted) renderer.fillRect(kMargin, y + 2, width - 2 * kMargin, libraryRowHeight - 4, true);
    const zmachine::StoryEntry& entry = library.stories[item];
    const char* badge = entry.hasAutoSave ? "AUTO" : (entry.hasSave ? "SAVE" : "");
    const int badgeWidth = badge[0] != '\0' ? renderer.getTextWidth(UI_10_FONT_ID, badge) + 12 : 0;
    const int available = std::max(20, width - 2 * kMargin - badgeWidth);
    const std::string visible = renderer.truncatedText(UI_12_FONT_ID, entry.name, available, EpdFontFamily::BOLD);
    const int inset = highlighted ? 8 : 0;
    renderer.drawText(UI_12_FONT_ID, kMargin + inset, y + 15, visible.c_str(), !highlighted, EpdFontFamily::BOLD);
    if (badge[0] != '\0') {
      renderer.drawText(UI_10_FONT_ID, width - kMargin - inset - renderer.getTextWidth(UI_10_FONT_ID, badge), y + 18,
                        badge, !highlighted, EpdFontFamily::REGULAR);
    }
  }

  // FORK CHANGE (CrossRetro): PREV / NEXT, drawn hollow when there is no page
  // that way (and a tap there does nothing).
  if (prevPageRect.w > 0) {
    const int page = libraryTopRow / libraryPageRows;
    const int pages = (library.count + libraryPageRows - 1) / libraryPageRows;
    const Hit buttons[2] = {prevPageRect, nextPageRect};
    for (int i = 0; i < 2; ++i) {
      const bool live = i == 0 ? page > 0 : page + 1 < pages;
      const Hit& b = buttons[i];
      const char* label = i == 0 ? "< PREV" : "NEXT >";
      if (live) {
        renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 8, Color::Black);
      } else {
        renderer.drawRoundedRect(b.x, b.y, b.w, b.h, 2, 8, true);
      }
      const int labelWidth = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, b.x + (b.w - labelWidth) / 2, b.y + 12, label, !live, EpdFontFamily::BOLD);
    }
    char pageLabel[24];
    std::snprintf(pageLabel, sizeof(pageLabel), "PAGE %d OF %d", page + 1, pages);
    const int labelWidth = renderer.getTextWidth(UI_10_FONT_ID, pageLabel);
    renderer.drawText(UI_10_FONT_ID, (width - labelWidth) / 2, prevPageRect.y + 15, pageLabel, true,
                      EpdFontFamily::REGULAR);
  }
}

void ZMachineActivity::stepLibraryPage(const int step) {
  RenderLock renderLock;
  const int rows = libraryRowsPerPage();
  const int pages = (library.count + rows - 1) / rows;
  const int last = std::max(0, (pages - 1) * rows);
  const int clamped = std::clamp(libraryTopRow + step * rows, 0, last);
  if (clamped == libraryTopRow) return;
  libraryTopRow = clamped;
  // A highlight follows to the new page rather than pointing off screen.
  if (librarySelected >= 0) librarySelected = libraryTopRow;
  requestUpdate();
}

void ZMachineActivity::moveLibrarySelection(const int step) {
  RenderLock renderLock;
  if (library.count == 0) return;
  const int rows = libraryRowsPerPage();
  const int next = librarySelected < 0 ? libraryTopRow : std::clamp(librarySelected + step, 0, library.count - 1);
  librarySelected = next;
  // Walking off the page turns it.
  if (next < libraryTopRow || next >= libraryTopRow + rows) libraryTopRow = (next / rows) * rows;
  requestUpdate();
}

void ZMachineActivity::drawGame() {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  layoutGame(width, height);

  char versionLabel[16] = {};
  if (machine != nullptr) {
    std::snprintf(versionLabel, sizeof(versionLabel), "V%d", machine->version());
  }
  drawHeader(versionLabel);

  if (machine == nullptr) {
    renderer.drawCenteredText(UI_12_FONT_ID, height / 2 - 20, "THE STORY COULD NOT START", true, EpdFontFamily::BOLD);
    if (errorText[0] != '\0') renderer.drawCenteredText(UI_10_FONT_ID, height / 2 + 10, errorText, true);
    renderer.drawCenteredText(UI_10_FONT_ID, height - 30, "BACK TO RETURN TO THE LIBRARY", true);
    return;
  }

  int y = toybox::chromeBelow(kHeaderHeight);
  if (machine->version() == 3) {
    char room[64] = {};
    machine->statusRoom(room, sizeof(room));
    renderer.drawText(UI_10_FONT_ID, kMargin, y, room, true, EpdFontFamily::BOLD);
    char score[64] = {};
    if (machine->isTimeGame()) {
      std::snprintf(score, sizeof(score), "TIME %d:%02d", machine->statusScore() & 0xFF, machine->statusMoves() & 0xFF);
    } else {
      std::snprintf(score, sizeof(score), "SCORE %d  MOVES %d", machine->statusScore(), machine->statusMoves());
    }
    const int scoreWidth = renderer.getTextWidth(UI_10_FONT_ID, score);
    renderer.drawText(UI_10_FONT_ID, width - kMargin - scoreWidth, y, score, true, EpdFontFamily::REGULAR);
    y += renderer.getLineHeight(UI_10_FONT_ID) + 2;
    renderer.drawLine(kMargin, y, width - kMargin, y, true);
    y += 6;
  } else {
    const int lines = machine->upperHeight();
    const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID) + 1;
    for (int row = 0; row < lines; ++row) {
      const char* text = machine->upperLine(row);
      if (text[0] == '\0') continue;
      renderer.drawText(UI_10_FONT_ID, kMargin, y + row * lineHeight, text, true, EpdFontFamily::REGULAR);
    }
    if (lines > 0) {
      y += lines * lineHeight + 2;
      renderer.drawLine(kMargin, y, width - kMargin, y, true);
      y += 6;
    }
  }

  const int readerFont = SETTINGS.getReaderFontId();
  wrapTranscript(width - 2 * kMargin, readerFont);
  const int lineHeight = std::max(1, renderer.getLineHeight(readerFont) + 2);
  int visible = std::max(1, (transcriptBottom - transcriptTop) / lineHeight);
  const int maximumScroll = std::max(0, wrappedCount - visible);
  scrollLines = std::clamp(scrollLines, 0, maximumScroll);
  const int first = std::max(0, wrappedCount - visible - scrollLines);
  const int last = std::min(wrappedCount, first + visible);
  char line[256];
  int drawY = transcriptTop;
  if (wrappedCount == 0 && !storyEndedOrFailed()) {
    renderer.drawText(readerFont, kMargin, drawY, "TYPE LOOK TO SEE WHERE YOU ARE.", true, EpdFontFamily::REGULAR);
  }
  for (int i = first; i < last; ++i) {
    const size_t length = std::min<size_t>(wrapped[i].length, sizeof(line) - 1);
    if (length > 0) {
      std::memcpy(line, machine->transcript() + wrapped[i].start, length);
      line[length] = '\0';
      renderer.drawText(readerFont, kMargin, drawY, line, true, EpdFontFamily::REGULAR);
    }
    drawY += lineHeight;
  }

  if (storyEndedOrFailed()) {
    renderer.fillRect(typeRect.x, typeRect.y, typeRect.w, typeRect.h, true);
    const char* message = errorText[0] != '\0' ? "ERROR -- TAP TO RETURN" : "THE END -- TAP TO RETURN";
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, message);
    renderer.drawText(UI_10_FONT_ID, typeRect.x + (typeRect.w - textWidth) / 2, typeRect.y + 12, message, false,
                      EpdFontFamily::BOLD);
    return;
  }

  for (int i = 0; i < shortcutCount; ++i) {
    const Hit& rect = shortcutRect[i];
    renderer.drawRect(rect.x, rect.y, rect.w, rect.h, true);
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, kShortcutLabels[i]);
    renderer.drawText(UI_10_FONT_ID, rect.x + (rect.w - textWidth) / 2, rect.y + 8, kShortcutLabels[i], true,
                      EpdFontFamily::REGULAR);
  }

  renderer.fillRect(typeRect.x, typeRect.y, typeRect.w, typeRect.h, true);
  const char* prompt = waitStatus == zmachine::RunStatus::NeedChar ? "PRESS A KEY" : "TYPE A COMMAND";
  const int promptWidth = renderer.getTextWidth(UI_12_FONT_ID, prompt);
  renderer.drawText(UI_12_FONT_ID, typeRect.x + (typeRect.w - promptWidth) / 2, typeRect.y + 11, prompt, false,
                    EpdFontFamily::BOLD);
}

void ZMachineActivity::handleLibraryTap(const int x, const int y) {
  bool back = false;
  int open = -1;
  int page = 0;
  {
    RenderLock renderLock;
    if (hitRect(backRect, x, y)) {
      back = true;
    } else if (hitRect(prevPageRect, x, y)) {
      page = -1;
    } else if (hitRect(nextPageRect, x, y)) {
      page = 1;
    } else if (prevPageRect.w > 0 && y >= prevPageRect.y) {
      // The gap between the two buttons is not a row.
    } else if (y >= libraryFirstRowY && libraryRowHeight > 0) {
      const int row = libraryTopRow + (y - libraryFirstRowY) / libraryRowHeight;
      if (row >= 0 && row < library.count) open = row;
    }
  }
  if (back) {
    shelf::leave(renderer, mappedInput);
    return;
  }
  if (page != 0) {
    stepLibraryPage(page);
    return;
  }
  if (open >= 0) openStory(open);
}

void ZMachineActivity::handleGameTap(const int x, const int y) {
  enum class Action : uint8_t { None, Leave, Keyboard, Shortcut };
  Action action = Action::None;
  int shortcut = -1;
  {
    RenderLock renderLock;
    if (hitRect(backRect, x, y)) {
      action = Action::Leave;
    } else if (storyEndedOrFailed()) {
      if (hitRect(typeRect, x, y)) action = Action::Leave;
    } else if (hitRect(typeRect, x, y)) {
      action = Action::Keyboard;
    } else {
      for (int i = 0; i < shortcutCount; ++i) {
        if (hitRect(shortcutRect[i], x, y)) {
          action = Action::Shortcut;
          shortcut = i;
          break;
        }
      }
    }
  }
  if (action == Action::Leave) {
    leaveGame();
  } else if (action == Action::Keyboard) {
    openKeyboard();
  } else if (action == Action::Shortcut && shortcut >= 0) {
    submit(kShortcutCommands[shortcut]);
  }
}

void ZMachineActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (screen == Screen::Game) {
      leaveGame();
    } else {
      shelf::leave(renderer, mappedInput);
    }
    return;
  }

  const bool up = mappedInput.wasReleased(MappedInputManager::Button::Up);
  const bool down = mappedInput.wasReleased(MappedInputManager::Button::Down);
  if (screen == Screen::Library) {
    const int pages = (library.count + libraryRowsPerPage() - 1) / libraryRowsPerPage();
    const MappedInputManager::SwipeDir librarySwipe = mappedInput.wasSwipe();
    const bool pageForward = down || librarySwipe == MappedInputManager::SwipeDir::Up;
    const bool pageBackward = up || librarySwipe == MappedInputManager::SwipeDir::Down;
    (void)pages;
    if (pageForward || pageBackward) {
      stepLibraryPage(pageForward ? 1 : -1);
      return;
    }
    // FORK CHANGE (CrossRetro): the X4's front keys. Left and Right walk a
    // highlight up and down the list, turning the page at its edges, and
    // Confirm opens the highlighted story (the first on the page if none is).
    // None of the three exists on the X4 Pro, where a row is tapped.
    if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
      moveLibrarySelection(-1);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
      moveLibrarySelection(1);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      const int story = librarySelected >= 0 ? librarySelected : libraryTopRow;
      if (story >= 0 && story < library.count) openStory(story);
      return;
    }
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenTapped(x, y)) handleLibraryTap(x, y);
    return;
  }

  if (up || down) {
    RenderLock renderLock;
    layoutGame(renderer.getScreenWidth(), renderer.getScreenHeight());
    const int maximumScroll = std::max(0, wrappedCount - visibleLines);
    const int step = std::max(1, visibleLines - 1);
    const int next = scrollLines + (up ? step : -step);
    const int clamped = std::clamp(next, 0, maximumScroll);
    if (clamped != scrollLines) {
      scrollLines = clamped;
      requestUpdate();
    }
    return;
  }

  const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    RenderLock renderLock;
    layoutGame(renderer.getScreenWidth(), renderer.getScreenHeight());
    const int maximumScroll = std::max(0, wrappedCount - visibleLines);
    const int step = std::max(1, visibleLines - 1);
    const int next = scrollLines + (swipe == MappedInputManager::SwipeDir::Down ? step : -step);
    const int clamped = std::clamp(next, 0, maximumScroll);
    if (clamped != scrollLines) {
      scrollLines = clamped;
      requestUpdate();
    }
    return;
  }

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) handleGameTap(x, y);
}

void ZMachineActivity::render(RenderLock&&) {
  const bool flash = flashOnNextPaint;
  flashOnNextPaint = false;
  renderer.clearScreen();
  if (screen == Screen::Library) {
    drawLibrary();
  } else {
    drawGame();
  }
  renderer.displayBuffer(flash ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
}
