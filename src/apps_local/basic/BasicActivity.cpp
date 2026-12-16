#include "BasicActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "../../activities/util/KeyboardEntryActivity.h"
#include "../../components/HeaderBackTapTarget.h"
#include "../AppMemory.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "BasicPrograms.h"

namespace {

constexpr char kProgDir[] = "/Games/BASIC";
constexpr char kExt[] = ".bas";
constexpr char kTag[] = "BASIC";

// The chrome band and the button hints strip, matching BaseTheme's metrics.
constexpr int kChromeH = 44;
constexpr int kHintsH = 40;
// toybox::kButtonFontId (Jersey 14) for the terminal, kUiFontId (Jersey 20)
// for the picker and the band.
constexpr int kTerminalFont = 0x70B0'0009;
constexpr int kPickerFont = 0x70B0'0002;
constexpr int kTitleFont = 0x70B0'0002;

bool endsWithBas(const char* name) {
  const size_t length = std::strlen(name);
  constexpr size_t extLength = 4;
  if (length <= extLength) return false;
  for (size_t i = 0; i < extLength; ++i) {
    char a = name[length - extLength + i];
    const char b = kExt[i];
    if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
    if (a != b) return false;
  }
  return true;
}

int ciCompare(const char* a, const char* b) {
  while (*a != '\0' && *b != '\0') {
    char ca = *a, cb = *b;
    if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
    if (ca != cb) return ca < cb ? -1 : 1;
    ++a;
    ++b;
  }
  if (*a == *b) return 0;
  return *a == '\0' ? -1 : 1;
}

// Trims ".bas" off a file name for the picker row.
void rowName(const char* file, char* out, const size_t outSize) {
  size_t n = std::strlen(file);
  if (n > 4 && file[n - 4] == '.') n -= 4;
  if (n >= outSize) n = outSize - 1;
  std::memcpy(out, file, n);
  out[n] = '\0';
}

}  // namespace

std::unique_ptr<Activity> BasicActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<BasicActivity>(renderer, mappedInput);
}

BasicActivity::~BasicActivity() {
  basic::freeBytes(entries);
  entries = nullptr;
}

void BasicActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  // X4 has no PSRAM: use the internal-RAM limits (16KB program, smaller
  // variables, arrays, DATA and literal pool). Larger boards keep the PSRAM
  // profile. The allocator hook outlives the activity, so the interpreter's
  // destructor frees through the same route.
  basic::setMemoryProfile(appmem::hasPsram() ? basic::MemoryProfile::Full : basic::MemoryProfile::Internal);
  static bool allocatorSet = false;
  if (!allocatorSet) {
    allocatorSet = true;
    basic::setAllocator(appmem::alloc, appmem::release);
  }
  screen = Screen::Picker;
  scanFiles();
  requestUpdate();
}

void BasicActivity::scanFolder(const char* folder) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  auto dir = Storage.open(folder);
  if (!dir || !dir.isDirectory()) return;
  auto name = makeUniqueNoThrow<char[]>(96);
  if (!name) {
    LOG_ERR(kTag, "OOM: scan buffer");
    return;
  }
  const bool top = std::strcmp(folder, kProgDir) == 0;
  // Subfolder names, scanned after this folder closes: a collection copied in
  // as a folder of its own (101-BASIC-Computer-Games-main/) shows up too.
  char subs[kMaxSubfolders][48];
  int subCount = 0;
  for (auto entry = dir.openNextFile(); entry && entryCount < kMaxEntries - basic::demoCount();
       entry = dir.openNextFile()) {
    entry.getName(name.get(), 96);
    if (name[0] == '.') continue;
    if (entry.isDirectory()) {
      if (top && subCount < kMaxSubfolders && std::strlen(name.get()) < sizeof(subs[0])) {
        std::snprintf(subs[subCount++], sizeof(subs[0]), "%s", name.get());
      }
      continue;
    }
    if (!endsWithBas(name.get())) continue;
    Entry& e = entries[entryCount];
    const int n = std::snprintf(e.path, sizeof(e.path), "%s/%s", folder, name.get());
    if (n < 0 || n >= static_cast<int>(sizeof(e.path))) continue;  // a path too long to open
    rowName(name.get(), e.name, sizeof(e.name));
    e.demo = false;
    e.demoIndex = -1;
    ++entryCount;
  }
  dir.close();
  for (int i = 0; i < subCount; ++i) {
    char path[128];
    std::snprintf(path, sizeof(path), "%s/%s", kProgDir, subs[i]);
    scanFolder(path);
  }
#else
  (void)folder;
#endif
}

void BasicActivity::scanFiles() {
  entryCount = 0;
  selected = 0;
  pickerTop = 0;
  if (entries == nullptr) {
    entries = static_cast<Entry*>(basic::allocBytes(sizeof(Entry) * kMaxEntries));
    if (entries == nullptr) {
      LOG_ERR(kTag, "OOM: program list");
      return;
    }
  }

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Created if missing, so the folder is discoverable from the web portal's
  // file manager before anybody has put a program in it, the way the Game Boy
  // app's ROM folder is.
  Storage.mkdir(kProgDir);
#endif
  scanFolder(kProgDir);

  // Alphabetical, card files first. An insertion sort: a few hundred rows, once.
  for (int i = 1; i < entryCount; ++i) {
    const Entry key = entries[i];
    int j = i - 1;
    while (j >= 0 && ciCompare(entries[j].name, key.name) > 0) {
      entries[j + 1] = entries[j];
      --j;
    }
    entries[j + 1] = key;
  }

  // The built-in demos, always present, so an empty card still opens something.
  for (int i = 0; i < basic::demoCount() && entryCount < kMaxEntries; ++i) {
    Entry& e = entries[entryCount];
    std::snprintf(e.name, sizeof(e.name), "%s", basic::demoAt(i).name);
    e.path[0] = '\0';
    e.demo = true;
    e.demoIndex = i;
    ++entryCount;
  }
}

void BasicActivity::openEntry(const int index) {
  if (entries == nullptr || index < 0 || index >= entryCount) return;
  selected = index;
  terminal.clear();
  viewBack = 0;
  dirty = true;
  inputPending = false;
  inputGate = false;

  const Entry& e = entries[index];
  if (e.demo) {
    if (!interpreter.load(basic::demoAt(e.demoIndex).source)) {
      LOG_ERR(kTag, "the built-in program did not load");
      return;
    }
  } else {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
    // Read through the interpreter's own hook, so a 64KB program never
    // sits in internal DRAM. Freed through the same hook either way.
    const size_t programLimit = basic::maxProgramBytes();
    void* mem = basic::allocBytes(programLimit + 1);
    if (mem == nullptr) {
      LOG_ERR(kTag, "OOM: %u program bytes", static_cast<unsigned>(programLimit));
      return;
    }
    char* text = static_cast<char*>(mem);
    const size_t got = Storage.readFileToBuffer(e.path, text, programLimit);
    text[got] = '\0';
    if (got == 0) {
      LOG_ERR(kTag, "%s read as empty", e.path);
      basic::freeBytes(mem);
      return;
    }
    const bool loaded = interpreter.load(text);
    basic::freeBytes(mem);
    if (!loaded) return;
#else
    return;
#endif
  }
  interpreter.run();
  screen = Screen::Run;
  requestUpdate();
}

const char* BasicActivity::chainRead(void* ctx, const char* name) {
  auto* self = static_cast<BasicActivity*>(ctx);
  (void)self;  // the read needs no per-run state; the hook carries it for symmetry
  if (name == nullptr || name[0] == '\0') return nullptr;
  const size_t programLimit = basic::maxProgramBytes();
  void* mem = basic::allocBytes(programLimit + 1);
  if (mem == nullptr) {
    LOG_ERR(kTag, "OOM: %u chain bytes", static_cast<unsigned>(programLimit));
    return nullptr;
  }
  char* text = static_cast<char*>(mem);
  char path[160];
  static constexpr const char* kExts[] = {".BAS", ".bas", ""};
  for (const char* ext : kExts) {
    std::snprintf(path, sizeof(path), "%s/%s%s", kProgDir, name, ext);
    const size_t got = Storage.readFileToBuffer(path, text, programLimit);
    text[got] = '\0';
    if (got > 0) return text;
  }
  basic::freeBytes(mem);
  return nullptr;
}

void BasicActivity::stopRun() {  screen = Screen::Picker;
  viewBack = 0;
  inputPending = false;
  inputGate = false;
  requestUpdate();
}

void BasicActivity::pumpOnce() {
  const int beforeCount = terminal.count();
  const int beforeLen = terminal.currentLen();
  const basic::Status st = interpreter.pump(4000);
  const bool grew = terminal.count() != beforeCount || terminal.currentLen() != beforeLen;
  dirty = dirty || grew;
  if (grew) viewBack = 0;  // new output snaps the view back to the bottom

  if (st == basic::Status::NeedInput) {
    // Hold the keyboard until the reader confirms: the terminal with the
    // program's prompt -- and usually its instructions -- is the screen to
    // study first. Confirm opens the keyboard; the side keys scroll.
    if (!inputPending && !inputGate) {
      inputGate = true;
      viewBack = 0;
      dirty = false;
      requestUpdate();
    }
    return;
  }
  if (st != basic::Status::Running && (dirty || grew)) {
    // A running program never repaints per PRINT: the e-ink refresh would
    // swamp the loop. The terminal is drawn when the program stops, waits
    // or ends, which is the only moment the reader can act on it anyway.
    dirty = false;
    requestUpdate();
  }
}

void BasicActivity::scrollTranscript(const int delta) {
  int to = viewBack + delta;
  const int most = terminal.count() + 1 - terminalRows();
  if (to > most) to = most;
  if (to < 0) to = 0;
  if (to == viewBack) return;
  viewBack = to;
  requestUpdate();
}

void BasicActivity::askInput() {
  inputPending = true;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "INPUT", "", 80, InputType::Text);
  if (!keyboard) {
    LOG_ERR(kTag, "OOM: input keyboard");
    inputPending = false;
    interpreter.requestBreak();
    (void)interpreter.pump(1);
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    inputPending = false;
    inputGate = false;
    if (result.isCancelled) {
      // Cancelling the keyboard breaks the program, the way Ctrl-C got you
      // out of a stuck INPUT on a real MS BASIC.
      interpreter.requestBreak();
      (void)interpreter.pump(1);
      requestUpdate();
      return;
    }
    char line[96];
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    const size_t n = text.size() < sizeof(line) - 1 ? text.size() : sizeof(line) - 1;
    std::memcpy(line, text.c_str(), n);
    line[n] = '\0';
    interpreter.provideInput(line);
    // The echo is on the terminal. A re-prompt (a bad value) repaints once
    // through the gate branch in pumpOnce, not twice.
    if (interpreter.status() != basic::Status::NeedInput) requestUpdate();
  });
}

void BasicActivity::bodyRect(int& top, int& bottom, int& left, int& right) const {
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  top = kChromeH + 4;
  bottom = h - kHintsH - 4;
  left = 4;
  right = w - 4;
}

int BasicActivity::pickerRows() const {
  int top = 0, bottom = 0, left = 0, right = 0;
  bodyRect(top, bottom, left, right);
  // the foot keeps a line for the "21-40 OF 112" counter
  const int rows = (bottom - top - renderer.getTextHeight(kTerminalFont) - 4) / 46;
  return rows > 0 ? rows : 1;
}

int BasicActivity::terminalRows() const {
  int top = 0, bottom = 0, left = 0, right = 0;
  bodyRect(top, bottom, left, right);
  const int rows = (bottom - top) / (renderer.getTextHeight(kTerminalFont) + 3);
  return rows > 1 ? rows : 1;
}

int BasicActivity::rowAt(const int tapY) const {
  int top = 0, bottom = 0, left = 0, right = 0;
  bodyRect(top, bottom, left, right);
  constexpr int kRowH = 46;
  if (tapY < top || (tapY - top) / kRowH >= pickerRows()) return -1;
  const int index = pickerTop + (tapY - top) / kRowH;
  if (index >= entryCount) return -1;
  return index;
}

void BasicActivity::drawChrome(const char* title) {
  const int w = renderer.getScreenWidth();
  int safeTop = 0, safeRight = 0, safeBottom = 0, safeLeft = 0;
  renderer.getOrientedViewableTRBL(&safeTop, &safeRight, &safeBottom, &safeLeft);
  renderer.fillRect(0, 0, w, kChromeH, true);
  // The same hand-drawn back chevron CalculatorActivity draws, recorded in
  // HeaderBackTapTarget so a tap on it arrives as Button::Back.
  const int box = kChromeH - safeTop - 8;
  const int boxX = 4;
  const int boxY = safeTop + 4;
  renderer.drawRoundedRect(boxX, boxY, box, box, 1, toybox::kPillRadius / 2, false);
  const int midY = boxY + box / 2;
  const int armX = boxX + box / 2 + box / 8;
  renderer.drawLine(armX, midY - box / 5, armX - box / 5, midY, 3, false);
  renderer.drawLine(armX - box / 5, midY, armX, midY + box / 5, 3, false);
  HeaderBackTapTarget::set(boxX, boxY, box, box);

  const int tw = renderer.getTextWidth(kTitleFont, title);
  const int th = renderer.getTextHeight(kTitleFont);
  renderer.drawText(kTitleFont, (w - tw) / 2, boxY + (box - th) / 2, title, false);
}

void BasicActivity::drawPicker() {
  drawChrome("BASIC");

  int top = 0, bottom = 0, left = 0, right = 0;
  bodyRect(top, bottom, left, right);
  constexpr int kRowH = 46;
  const int visible = pickerRows();

  // Keep the selection on screen.
  if (selected < pickerTop) pickerTop = selected;
  if (selected >= pickerTop + visible) pickerTop = selected - visible + 1;
  if (pickerTop < 0) pickerTop = 0;
  if (entries == nullptr) return;

  // Where the page sits in a long list, at the foot: "21-40 OF 112".
  if (entryCount > visible) {
    char where[32];
    const int last = pickerTop + visible < entryCount ? pickerTop + visible : entryCount;
    std::snprintf(where, sizeof(where), "%d-%d OF %d", pickerTop + 1, last, entryCount);
    const int ww = renderer.getTextWidth(kTerminalFont, where);
    renderer.drawText(kTerminalFont, right - ww - 6, bottom - renderer.getTextHeight(kTerminalFont), where, true);
  }

  for (int row = 0; row < visible; ++row) {
    const int index = pickerTop + row;
    if (index >= entryCount) break;
    const Entry& e = entries[index];
    const int y = top + row * kRowH;
    const bool on = index == selected;
    if (on) renderer.fillRect(left, y, right - left, kRowH - 4, true);
    renderer.drawText(kPickerFont, left + 10, y + 8, e.name, !on);
    if (e.demo) {
      const char* tag = "BUILT-IN";
      const int tw = renderer.getTextWidth(kPickerFont, tag);
      renderer.drawText(kPickerFont, right - tw - 10, y + 8, tag, !on);
    }
  }
}

void BasicActivity::drawTerminal() {
  if (entries == nullptr) return;
  const Entry& e = entries[selected];
  drawChrome(e.demo ? basic::demoAt(e.demoIndex).title : e.name);

  int top = 0, bottom = 0, left = 0, right = 0;
  bodyRect(top, bottom, left, right);
  drawTerminalBody(top, bottom, left, right - left);

  // The hint row doubles as the status line. Confirm opens the keyboard in
  // every reachable INPUT state, so the label is TYPE throughout.
  const basic::Status st = interpreter.status();
  const char* confirm = st == basic::Status::Running ? "BREAK"
                        : st == basic::Status::NeedInput ? "TYPE"
                                                         : "OK";
  const auto labels = mappedInput.mapLabels("Back", confirm, "SCROLL", "SCROLL");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void BasicActivity::drawTerminalBody(const int top, const int bottom, const int left, const int width) {
  const int cellW = width / basic::Terminal::kCols;
  const int lineH = renderer.getTextHeight(kTerminalFont) + 3;
  const int rows = (bottom - top) / lineH;
  if (rows <= 0 || cellW <= 0) return;

  // The whole transcript is the committed ring plus the line being typed.
  const int total = terminal.count() + 1;
  int start = total - rows - viewBack;
  if (start < 0) start = 0;

  char glyph[2] = {'\0', '\0'};
  int y = top;
  for (int row = 0; row < rows; ++row, y += lineH) {
    const int i = start + row;
    const char* text = i < terminal.count() ? terminal.line(i) : (i == terminal.count() ? terminal.current() : nullptr);
    if (text == nullptr) continue;
    for (int c = 0; text[c] != '\0' && c < basic::Terminal::kCols; ++c) {
      if (text[c] == ' ') continue;
      glyph[0] = text[c];
      renderer.drawText(kTerminalFont, left + c * cellW, y, glyph, true);
    }
  }
}

void BasicActivity::loop() {
  using B = MappedInputManager::Button;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (screen == Screen::Run) {
      stopRun();
    } else {
      shelf::leave(renderer, mappedInput);
    }
    return;
  }

  if (screen == Screen::Run) {
    const basic::Status st = interpreter.status();
    if (st == basic::Status::Running || st == basic::Status::NeedInput) {
      if (st == basic::Status::Running) {
        if (mappedInput.wasReleased(B::Confirm)) interpreter.requestBreak();
        pumpOnce();
        return;
      }
      // INPUT: the keyboard owns the screen once open; before that the
      // terminal stands readable and Confirm opens the keyboard.
      if (inputPending) return;
      if (mappedInput.wasReleased(B::Down)) {
        scrollTranscript(-1);
        return;
      }
      if (mappedInput.wasReleased(B::Up)) {
        scrollTranscript(1);
        return;
      }
      if (mappedInput.wasReleased(B::Confirm)) {
        inputGate = false;
        askInput();
        return;
      }
      if (!inputGate) pumpOnce();  // first sight of the prompt: paint and gate
      return;
    }

    // Finished, Error or Break: Confirm goes back to the picker, the side
    // keys scroll the transcript.
    if (mappedInput.wasReleased(B::Confirm)) {
      stopRun();
      return;
    }
    // A vertical swipe moves the transcript a screen at a time: drag it down
    // to read back, up to come forward again.
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Up) {
      scrollTranscript(swipe == MappedInputManager::SwipeDir::Down ? terminalRows() - 1 : -(terminalRows() - 1));
      return;
    }
    if (mappedInput.wasReleased(B::Down)) {
      scrollTranscript(-1);
      return;
    }
    if (mappedInput.wasReleased(B::Up)) {
      scrollTranscript(1);
      return;
    }
    return;
  }

  // Picker. A vertical swipe pages the list, the way the shelf pages: up for
  // the next page, down for the one before.
  const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const int page = pickerRows();
    int top = pickerTop + (swipe == MappedInputManager::SwipeDir::Up ? page : -page);
    if (top > entryCount - page) top = entryCount - page;
    if (top < 0) top = 0;
    if (top != pickerTop) {
      pickerTop = top;
      selected = top;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(B::Down)) {
    if (selected + 1 < entryCount) {
      ++selected;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(B::Up)) {
    if (selected > 0) {
      --selected;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    openEntry(selected);
    return;
  }

  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    const int row = rowAt(tapY);
    if (row >= 0) openEntry(row);
  }
}

void BasicActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (screen == Screen::Picker) {
    drawPicker();
    const auto labels = mappedInput.mapLabels("Back", "OPEN", "SEL", "SEL");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else {
    drawTerminal();
  }
  renderer.displayBuffer();
}

bool BasicActivity::preventAutoSleep() { return screen == Screen::Run; }
