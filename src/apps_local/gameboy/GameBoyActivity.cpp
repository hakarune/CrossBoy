#include "GameBoyActivity.h"

#include <HalDisplay.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <BoardConfig.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#endif

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "CgbDither.h"
#include "GameBoyScreens.h"
#include "fontIds.h"

namespace gb = gameboy;

namespace {

constexpr char TAG[] = "GAMEBOY";
using gb::kRomDir;
// Which ROM was last played, for the Continue row. A name, never an index: see
// GameBoyLibrary.h.
constexpr char kLastPlayedPath[] = "/.crosspoint/gameboy-last.txt";
constexpr int kTouchGap = 4;

uint64_t nowMicros() {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  return static_cast<uint64_t>(esp_timer_get_time());
#else
  return static_cast<uint64_t>(micros());
#endif
}

// PSRAM where there is PSRAM, the ordinary heap in the simulator. The ROM, the
// cartridge RAM and the two frame buffers are all big enough to matter: a 8MB
// cartridge in internal DRAM would not fit at all.
void* bigAlloc(const size_t bytes) {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  return std::malloc(bytes);
#endif
}

void bigFree(void* p) {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  heap_caps_free(p);
#else
  std::free(p);
#endif
}

bool hitRect(const int x, const int y, const int rx, const int ry, const int rw, const int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

// A merged GbPad as the emulator's joypad bits.
uint8_t joypadBitsForPad(const gb::GbPad& pad) {
  uint8_t mask = 0;
  if (pad.up) mask |= JOYPAD_UP;
  if (pad.down) mask |= JOYPAD_DOWN;
  if (pad.left) mask |= JOYPAD_LEFT;
  if (pad.right) mask |= JOYPAD_RIGHT;
  if (pad.a) mask |= JOYPAD_A;
  if (pad.b) mask |= JOYPAD_B;
  if (pad.start) mask |= JOYPAD_START;
  if (pad.select) mask |= JOYPAD_SELECT;
  return mask;
}

// The learner's and the mapping display's names for the eight inputs.
const char* gbInputLabel(const gb::GbInput input) {
  switch (input) {
    case gb::GbInput::Up:
      return "UP";
    case gb::GbInput::Down:
      return "DOWN";
    case gb::GbInput::Left:
      return "LEFT";
    case gb::GbInput::Right:
      return "RIGHT";
    case gb::GbInput::A:
      return "A";
    case gb::GbInput::B:
      return "B";
    case gb::GbInput::Start:
      return "START";
    case gb::GbInput::Select:
      return "SELECT";
  }
  return "?";
}

// Whether panel pixel (x, y) is black for Game Boy shade 0 (white, the
// lightest) to 3 (black). This panel is black and white only, so the two greys
// are dithered: one dot in four for light grey, three in four for dark.
// Ink-boy's dither, unchanged -- the pattern is what makes a Game Boy frame
// readable at one bit, and changing it would change every screenshot.
bool shadeIsBlack(const uint8_t shade, const int x, const int y) {
  switch (shade) {
    case 3:
      return true;
    case 2:
      return ((x ^ y) & 1) == 0 || (x & 1) == 0;
    case 1:
      return (x & 1) == 0 && (y & 1) == 0;
    default:
      return false;
  }
}

// Builds one panel row of the game a byte at a time: `count` game pixels read
// from `src` every `step` bytes, each `scale` panel pixels long. A game pixel
// becomes the bits patterns[shade][first panel pixel's parity] (1 = black, most
// significant first), so the row is about `count` table lookups.
constexpr int kMaxGameRowBytes = 64;
void buildGameRow(uint8_t* out, const uint8_t* src, const int step, const int count, const int scale,
                  const uint8_t (&patterns)[4][2]) {
  uint32_t acc = 0;
  int bits = 0;
  for (int g = 0; g < count; ++g) {
    acc = (acc << scale) | patterns[src[g * step] & 0x03][(g * scale) & 1];
    bits += scale;
    if (bits >= 8) {
      bits -= 8;
      *out++ = static_cast<uint8_t>(~(acc >> bits));  // the framebuffer's 1 is white
      acc &= (1u << bits) - 1u;
    }
  }
}

// patterns[fixedParity][shade][alongParity] for buildGameRow: the dither of
// shadeIsBlack() for a panel row whose fixed coordinate has parity fixedParity.
// alongIsX says whether the row runs along the dither's x.
void gamePatterns(uint8_t (&patterns)[2][4][2], const int scale, const bool alongIsX) {
  for (int fixed = 0; fixed < 2; ++fixed) {
    for (int shade = 0; shade < 4; ++shade) {
      for (int along0 = 0; along0 < 2; ++along0) {
        uint8_t pattern = 0;
        for (int k = 0; k < scale; ++k) {
          const int along = along0 + k;
          const bool black = alongIsX ? shadeIsBlack(shade, along, fixed) : shadeIsBlack(shade, fixed, along);
          pattern = static_cast<uint8_t>((pattern << 1) | (black ? 1 : 0));
        }
        patterns[fixed][shade][along0] = pattern;
      }
    }
  }
}

}  // namespace

std::unique_ptr<Activity> GameBoyActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<GameBoyActivity>(renderer, mappedInput);
}

GameBoyActivity::~GameBoyActivity() { cleanup(); }

void GameBoyActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  screen = Screen::Library;
  librarySelected = -1;
  libraryTopRow = 0;
  error[0] = '\0';
  saveMutex = xSemaphoreCreateMutex();
  if (saveMutex == nullptr) LOG_ERR(TAG, "Could not create the save mutex; saves will fail");

  // The monochrome profile until a ROM says otherwise. startGame() reloads for
  // the colour profile when the cartridge wants it.
  settingsAreColour = false;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  (void)gb::load(settings, settingsAreColour);
  // The pads' button mappings, shared by both colour profiles: a controller
  // does not change when the game does. See ControllerStore.h.
  (void)controllerStore.load();
#endif
  readPanelForTurbo();
  scanLibrary();
  requestUpdate();
}

void GameBoyActivity::onExit() {
  // Turbo first: the panel must be back to stock before anything else happens,
  // because leaving this activity is one of PLAN.md's six exit paths.
  //
  // lockHeld: ActivityManager::exitActivity() calls onExit() with the
  // RenderLock already taken, and that lock is not recursive.
  turbo.leaveGameScreen();
  applyTurboToDisplay(/*lockHeld=*/true);
  stopGame();
  // The lease never survives the app (BlePageTurner.h). releaseRadioForGamepad
  // is safe when none is held, and the reader's next tick starts page-turner
  // mode fresh.
  bleturner::releaseRadioForGamepad();
  renderer.setOrientation(GfxRenderer::Portrait);
  // Only here: cleanup() runs mid-session (every stopGame), and the next
  // startGame() in the same visit still needs the mutex.
  if (saveMutex != nullptr) {
    vSemaphoreDelete(saveMutex);
    saveMutex = nullptr;
  }
  Activity::onExit();
}

// PLAN.md asks for an autosave on exit, sleep and low battery. This is the
// sleep one: the reader calls it before the activity is replaced, and the
// emulator task has to be stopped before the save touches its cartridge RAM.
void GameBoyActivity::prepareForSleep() {
  if (screen == Screen::Playing || running.load(std::memory_order_acquire)) {
    // lockHeld: ActivityManager::prepareForSleep() holds the RenderLock.
    turbo.onSleep();
    applyTurboToDisplay(/*lockHeld=*/true);
    stopEmuTask();
    // Sleep counts like quitting: the player's SAVE.
    if (!saveCartRam(gb::SaveSlot::Save)) LOG_ERR(TAG, "Save failed before sleep: %s", savePath);
  }
  // Sleep drops the lease whatever the app did (Runtime.cpp does it too, in
  // beforeSleep); doing it here as well keeps the app's own state honest.
  bleturner::releaseRadioForGamepad();
}

void GameBoyActivity::goTo(const Screen next) {
  // The ONE place turbo is armed or dropped. Every screen change goes through
  // here, so there is no path that enters the emulator without arming it or
  // leaves without dropping it -- which is what makes PLAN.md's "reset on every
  // exit path" structural rather than six things to remember.
  const bool wasDriving = turbo.driving();
  if (next == Screen::Playing && running.load(std::memory_order_acquire)) {
    turbo.enterGameScreen();
  } else {
    turbo.leaveGameScreen();
  }
  if (turbo.driving() != wasDriving) applyTurboToDisplay();

  if (next == Screen::Controllers) {
    // The screen pairs and scans, and the lease is what puts the radio up for
    // it. A refusal (the heap refused the stack) shows in the status line.
    controllersView = gbui::ControllerView::Menu;
    controllersSelected = -1;
    learner.cancel();
    if (!bleturner::gamepadLeaseHeld()) (void)bleturner::takeRadioForGamepad();
    controllersSignature = 0;  // force the first repaint to show the radio's state
  }

  // The chrome forces Portrait in render(); the game's own orientation must be
  // restored before loop() hit-tests the next touch against the game controls.
  if (next == Screen::Playing) {
    renderer.setOrientation(portrait ? GfxRenderer::Portrait : GfxRenderer::LandscapeCounterClockwise);
  }

  // Pause the game behind the chrome. The emulator task keeps running for its
  // autosave and cleaning timer, but runEmulation() stops advancing frames.
  // Held inputs are cleared here because the game screen is the only place
  // that samples them; without this a side key or pad button held when the
  // menu opens stays pressed in the core for the whole menu visit.
  if (screen == Screen::Playing && next != Screen::Playing) {
    emuPaused.store(true, std::memory_order_release);
    physicalJoypadMask = 0;
    touchJoypadMask = 0;
    gamepadJoypadMask = 0;
    activeTouch = TouchControl::None;
    applyJoypad();
  } else if (next == Screen::Playing) {
    emuPaused.store(false, std::memory_order_release);
  }

  screen = next;
  displayDue.store(true, std::memory_order_release);
  fullRefreshDue.store(true, std::memory_order_release);
  requestUpdate();
}

// --- turbo -----------------------------------------------------------------

// Which panel this reader has, read ONCE at entry. Ink-boy's
// `fastRefreshValidated()`: UC8279 at variant 0x68 and nothing else. The label
// is carried so the settings row can name what it found rather than refusing
// mysteriously.
void GameBoyActivity::readPanelForTurbo() {
  // 32, not 24. host-tests/fmtwidth reasons about the format rather than the
  // values: "%s-%02X" against the longest controller name can print 29
  // characters, so 24 was provably too small even though every real label is
  // nine. Ink-boy's panelName() uses 24 and nothing in its tree checks.
  static char label[32] = "simulator";
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  const char* name = "other";
  switch (BoardConfig::ACTIVE.displayController) {
    case BoardConfig::DisplayController::SSD1677:
      name = "SSD1677";
      break;
    case BoardConfig::DisplayController::UC8179:
      name = "UC8179";
      break;
    case BoardConfig::DisplayController::UC8279:
      name = "UC8279";
      break;
    case BoardConfig::DisplayController::UC8253:
      name = "UC8253";
      break;
    default:
      break;
  }
  const uint8_t variant = BoardConfig::ACTIVE.displayControllerVariant;
  std::snprintf(label, sizeof(label), "%s-%02X", name, variant);
  const bool supported = BoardConfig::ACTIVE.displayController == BoardConfig::DisplayController::UC8279 &&
                         variant == gb::kValidatedVariant;
#else
  // The simulator has no panel to validate, so turbo is never offered there.
  const bool supported = false;
#endif
  turbo.setPanel(supported, label);
  // 2 is Turbo enabled, 1 is disabled and 0 is a card that has never answered
  // the warning. Any non-zero value therefore means the warning was read, so
  // Cancel and turning Turbo off do not raise it again.
  turbo.restore(settings.refresh == 2, settings.refresh != 0);
}

// The one place the display is told about turbo.
//
// The four values are Ink-boy's measured preset: the stock X3 UC8279 DU bank at
// 40% of its frame counts, the PLL at 0x0F, and the display SPI at the
// controller's 20MHz rating instead of the driver's 10. Together they take a
// refresh from about 680ms to about 276ms on the validated panel.
//
// STOCK IS ALL ZEROES, and that is the whole safety property: tuning (0, 0),
// DU scale 0, diff window off and SPI 0 is exactly what the driver did before
// this API existed, and every PanelDriver base implementation is a no-op. So a
// panel that has not implemented turbo is unaffected by either branch, and
// leaving the game restores stock by passing zeroes rather than by remembering
// what the values used to be.
void GameBoyActivity::applyTurboToDisplay(const bool lockHeld) {
  const bool driving = turbo.driving();
  LOG_INF(TAG, "turbo: %s (panel %s)", driving ? "driving" : "stock", turbo.panelLabel());
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  // The display calls need the render lock -- a refresh may be running on the
  // render task, and setDisplaySpiHz must not change the clock mid-transfer --
  // but the lock is NOT recursive and two of the callers already hold it. See
  // the note on the declaration.
  {
    const auto apply = [&]() {
      display.setFastRefreshTuning(0, driving ? kTurboPll : 0);
      display.setFastRefreshDuScale(driving ? kTurboDuPercent : 0);
      // Asked for, but the UC8279 driver deliberately does not implement it:
      // CrossRetro already has its own changed-rectangle path in
      // displayWindow(), and the two overlap. Harmless -- the PanelDriver base
      // is a no-op -- and left in so turning it on is a one-line driver
      // change rather than an app change. See PROGRESS.md.
      display.setFastRefreshDiffWindow(driving);
      display.setDisplaySpiHz(driving ? kTurboSpiHz : 0);
    };
    if (lockHeld) {
      apply();
    } else {
      RenderLock lock(*this);
      apply();
    }
  }
#else
  (void)lockHeld;
#endif
  // A cleaning refresh next, either way: entering turbo changes how the panel
  // is driven and leaving it changes back, and both want the ghosting scrubbed.
  fullRefreshDue.store(true, std::memory_order_release);
}

// --- the library -----------------------------------------------------------

void GameBoyActivity::scanLibrary() {
  // Cleared in place, NOT `library = gb::Library{}`. Library holds roms[64] of
  // char[65], so assigning a default-constructed one puts a 4.3KB temporary on
  // the stack before the copy -- on the main loop task, for no gain. addRom
  // writes every entry it counts, so the count and the Continue index are the
  // whole reset.
  library.count = 0;
  library.continueIndex = -1;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Created if missing, so the folder is discoverable from the web portal's
  // file manager before anybody has put a ROM in it. PLAN.md asks for this.
  Storage.mkdir(kRomDir);

  auto dir = Storage.open(kRomDir);
  if (dir && dir.isDirectory()) {
    // One allocation for the three buffers rather than 1.5KB of stack per
    // iteration: AGENTS.md caps locals at 256 bytes and asks for
    // makeUniqueNoThrow for anything bigger.
    auto name = makeUniqueNoThrow<char[]>(gb::kMaxRomName + 16);
    auto full = makeUniqueNoThrow<char[]>(gb::kMaxPathLength);
    auto sav = makeUniqueNoThrow<char[]>(gb::kMaxPathLength);
    if (!name || !full || !sav) {
      LOG_ERR(TAG, "OOM: scan buffers");
      return;
    }
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      if (entry.isDirectory()) continue;
      entry.getName(name.get(), gb::kMaxRomName + 16);
      if (!gb::isRomFilename(name.get())) continue;

      // Whether a save sits beside it, which is what lets the list say which
      // games are in progress without opening any of them.
      bool hasSave = false;
      if (std::snprintf(full.get(), gb::kMaxPathLength, "%s/%s", kRomDir, name.get()) > 0 &&
          gb::saveFilePathFor(full.get(), sav.get(), gb::kMaxPathLength)) {
        hasSave = Storage.exists(sav.get());
      }
      gb::addRom(library, name.get(), hasSave);
    }
  }
#endif

  // Alphabetical first, THEN resolve Continue: sortByName() invalidates any
  // index taken before it and clears continueIndex to force this order.
  gb::sortByName(library);
  char last[gb::kMaxRomName + 1] = {};
  if (loadLastPlayed(last, sizeof(last))) gb::resolveContinue(library, last);
}

bool GameBoyActivity::loadLastPlayed(char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kLastPlayedPath)) return false;
  char buffer[gb::kMaxRomName + 8] = {};
  if (Storage.readFileToBuffer(kLastPlayedPath, buffer, sizeof(buffer)) == 0) return false;
  // One line, trimmed: the file is written by this app but a card can be edited
  // by hand and a trailing newline would stop every name matching.
  size_t n = 0;
  while (buffer[n] != '\0' && buffer[n] != '\n' && buffer[n] != '\r') ++n;
  if (n == 0 || n + 1 > outSize) return false;
  for (size_t i = 0; i < n; ++i) out[i] = buffer[i];
  out[n] = '\0';
  return true;
#else
  return false;
#endif
}

bool GameBoyActivity::rememberLastPlayed() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (playingName[0] == '\0') return false;
  (void)Storage.mkdir("/.crosspoint");
  char line[gb::kMaxRomName + 2];
  const int used = std::snprintf(line, sizeof(line), "%s\n", playingName);
  if (used <= 0 || static_cast<size_t>(used) >= sizeof(line)) return false;
  return Storage.writeFile(kLastPlayedPath, String(line));
#else
  return false;
#endif
}

void GameBoyActivity::openRow(const int row) {
  const int rom = gb::romForRow(library, row);
  if (rom < 0) return;
  librarySelected = row;
  if (!startGame(library.roms[rom].name)) {
    // The Playing screen, NOT the library: `running` is false, so render()
    // draws the error screen with the reason in it and a tap goes back. Going
    // straight back to the library would throw the message away and the ROM
    // would just look like it did nothing.
    goTo(Screen::Playing);
    return;
  }
  goTo(choosingSlot ? Screen::ChooseSave : Screen::Playing);
}

// --- starting and stopping a game ------------------------------------------

bool GameBoyActivity::startGame(const char* filename) {
  stopGame();
  error[0] = '\0';
  fatal.store(false, std::memory_order_release);
  gameTitle[0] = '\0';
  for (bool& dirty : slotDirty) dirty = false;
  for (const char*& source : slotSource) source = nullptr;
  slotRecord = gb::SlotRecord{};
  choosingSlot = false;
  savedRecently = false;
  menuRequested = false;
  physicalJoypadMask = 0;
  touchJoypadMask = 0;
  gamepadJoypadMask = 0;
  activeTouch = TouchControl::None;

  std::snprintf(playingName, sizeof(playingName), "%s", filename);
  // Built into the member rather than a 512-byte stack local: romPath has to
  // hold it anyway, and the save paths are derived from the same string.
  romPath = std::string(kRomDir) + "/" + filename;
  if (romPath.size() + 1 > gb::kMaxPathLength) {
    showError("ROM path is too long");
    return false;
  }
  if (!gb::saveFilePathFor(romPath.c_str(), savePath, sizeof(savePath)) ||
      !gb::tempSavePathFor(savePath, tempSavePath, sizeof(tempSavePath)) ||
      !gb::backupSavePathFor(savePath, backupSavePath, sizeof(backupSavePath)) ||
      !gb::autoSavePathFor(savePath, autoSavePath, sizeof(autoSavePath)) ||
      !gb::tempSavePathFor(autoSavePath, autoTempSavePath, sizeof(autoTempSavePath)) ||
      !gb::backupSavePathFor(autoSavePath, autoBackupSavePath, sizeof(autoBackupSavePath)) ||
      !gb::slotRecordPathFor(savePath, slotRecordPath, sizeof(slotRecordPath))) {
    showError("Save path is too long");
    return false;
  }

  // The extension is the player's filename; the header is the cartridge's own
  // answer and wins. loadRom() reads the header, so the final choice is made
  // after it.
  useWalnutCgb = gb::isColourRomFilename(filename);
  if (!loadRom()) return false;
  useWalnutCgb = gb::isColourRomFilename(filename) || gb::headerWantsColour(rom[gb::kHeaderCgbFlag]);
  batteryBacked = useWalnutCgb || gb::isBatteryBackedCart(rom[gb::kHeaderCartType]);

  // A colour game keeps its own layout, so the profile is reloaded when the
  // cartridge disagrees with the extension.
  if (useWalnutCgb != settingsAreColour) {
    settingsAreColour = useWalnutCgb;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
    (void)gb::load(settings, settingsAreColour);
#endif
    // Turbo and the side-key swap are per colour profile like the layout.
    readPanelForTurbo();
  }
  applyLayoutFromSettings();

  if (!initEmulator()) return false;

  // The title from the header, which is what the band and the menu show. The
  // core's own getter is used where there is one; the header reader is the
  // fallback and the thing the host tests cover.
  char name[20] = {};
  if (useWalnutCgb) {
    walnut_cgb_get_rom_name(cgb, name);
  } else {
    gb_get_rom_name(gb, name);
  }
  if (name[0] == '\0') (void)gb::romTitleFromHeader(rom, romSize, name, sizeof(name));
  if (name[0] != '\0') {
    std::snprintf(gameTitle, sizeof(gameTitle), "%s", name);
  } else {
    std::snprintf(gameTitle, sizeof(gameTitle), "%s", useWalnutCgb ? "GAME BOY COLOR" : "GAME BOY");
  }

  // Which slot to start from. A cartridge without battery RAM has none.
  gb::SlotPlan plan = gb::SlotPlan::NewGame;
  if (cartRamSize != 0 && cartRam != nullptr && batteryBacked) {
    loadSlotRecord();
    slotSource[gb::slotIndex(gb::SaveSlot::Save)] = resolveSlot(gb::SaveSlot::Save);
    slotSource[gb::slotIndex(gb::SaveSlot::Auto)] = resolveSlot(gb::SaveSlot::Auto);
    const char* fromSave = slotSource[gb::slotIndex(gb::SaveSlot::Save)];
    const char* fromAuto = slotSource[gb::slotIndex(gb::SaveSlot::Auto)];
    const bool same = fromSave != nullptr && fromAuto != nullptr && slotFilesMatch(fromSave, fromAuto);
    plan = gb::slotPlanFor(fromSave != nullptr, fromAuto != nullptr, same);
  }
  if (plan == gb::SlotPlan::Ask) {
    // The cores are loaded and idle; finishStartGame() runs on the pick.
    choosingSlot = true;
    return true;
  }
  return finishStartGame(plan);
}

bool GameBoyActivity::finishStartGame(const gb::SlotPlan plan) {
  choosingSlot = false;
  if (cartRam != nullptr && cartRamSize != 0 && batteryBacked) std::memset(cartRam, 0, cartRamSize);
  if (plan == gb::SlotPlan::LoadSave || plan == gb::SlotPlan::LoadAuto) {
    const gb::SaveSlot slot = plan == gb::SlotPlan::LoadAuto ? gb::SaveSlot::Auto : gb::SaveSlot::Save;
    if (!readSlot(slotSource[gb::slotIndex(slot)])) return false;
    // The slot not loaded now holds a different game state, so the next write
    // to it is due even if the cartridge RAM never changes.
    slotDirty[gb::slotIndex(gb::SaveSlot::Save)] = slot != gb::SaveSlot::Save;
    slotDirty[gb::slotIndex(gb::SaveSlot::Auto)] = slot != gb::SaveSlot::Auto;
    LOG_INF(TAG, "Continuing from %s", slot == gb::SaveSlot::Auto ? "AUTO-SAVE" : "SAVE");
  }

  // Peanut-GB and Walnut-CGB both keep the RTC registers internally. Seed them
  // from the wall clock on launch; the emulator advances them while it runs.
  time_t rawTime = 0;
  std::time(&rawTime);
  struct tm timeInfo = {};
  localtime_r(&rawTime, &timeInfo);
  if (useWalnutCgb) {
    walnut_cgb_set_rtc(cgb, &timeInfo);
  } else {
    gb_set_rtc(gb, &timeInfo);
  }

  (void)rememberLastPlayed();
  applyJoypad();

  const uint64_t nowUs = nowMicros();
  nextFrameUs = nowUs;
  nextDisplayUs = nowUs + kDisplayPeriodUs;
  nextAutosaveUs = nowUs + kAutosavePeriodUs;
  nextCleanUs = nowUs + kCleanPeriodUs;
  displayDue.store(true, std::memory_order_release);
  fullRefreshDue.store(true, std::memory_order_release);
  running.store(true, std::memory_order_release);
  startEmuTask();
  // PLAN.md: auto-reconnect a bonded controller when the game starts.
  nextPadRetryMs = millis() + kPadReconnectMs;
  connectRememberedPad();
  LOG_INF(TAG, "Started %s (%u bytes, save=%u bytes)", gameTitle, static_cast<unsigned>(romSize),
          static_cast<unsigned>(cartRamSize));
  return true;
}

void GameBoyActivity::stopGame() {
  const bool wasRunning = running.exchange(false, std::memory_order_acq_rel);
  stopEmuTask();  // before the save and cleanup touch its state
  if (wasRunning) {
    if (!saveCartRam(gb::SaveSlot::Save)) LOG_ERR(TAG, "Save failed on the way out: %s", savePath);
    // The game is over: the radio goes back to page-turner ownership. A pad
    // still linked is dropped; re-entering a game takes the lease again.
    bleturner::releaseRadioForGamepad();
    gamepadJoypadMask = 0;
  }
  cleanup();
}

bool GameBoyActivity::loadRom() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  HalFile file;
  if (!Storage.openFileForRead(TAG, romPath.c_str(), file)) {
    showError("Unable to open the ROM");
    return false;
  }
  const uint64_t fileSize = file.fileSize64();
  if (fileSize < gb::kRomHeaderSize) {
    showError("ROM is too small to be a cartridge");
    return false;
  }

  uint8_t sizeCode = 0xFF;
  if (!file.seekSet(gb::kHeaderRomSizeCode) || file.read(&sizeCode, 1) != 1) {
    showError("ROM header could not be read");
    return false;
  }
  const size_t expected = gb::romSizeFromCode(sizeCode);
  if (expected == 0) {
    showError("Unsupported ROM size");
    return false;
  }
  if (fileSize < expected) {
    showError("ROM file is incomplete");
    return false;
  }

  // The size the HEADER declares, not the file's: some dump tools append
  // padding, and allocating that would waste PSRAM on every launch.
  rom = static_cast<uint8_t*>(bigAlloc(expected));
  if (rom == nullptr) {
    showError("Not enough memory for the ROM");
    return false;
  }
  if (!file.seekSet(0)) {
    showError("ROM seek failed");
    return false;
  }
  size_t offset = 0;
  while (offset < expected) {
    const size_t chunk = std::min<size_t>(16384, expected - offset);
    const int got = file.read(rom + offset, chunk);
    if (got <= 0) {
      showError("ROM read failed");
      return false;
    }
    offset += static_cast<size_t>(got);
  }
  romSize = expected;
  // Peanut-GB's RAM-size table stops at 5.
  if (rom[0x149] > 5) {
    showError("Unsupported cartridge RAM");
    return false;
  }
  return true;
#else
  showError("No storage on this build");
  return false;
#endif
}

bool GameBoyActivity::initEmulator() {
  if (useWalnutCgb) {
    int result = WALNUT_CGB_INIT_OUT_OF_MEMORY;
    cgb = walnut_cgb_create(rom, romSize, &GameBoyActivity::walnutLcdDrawLine, &GameBoyActivity::walnutFatalError, this,
                            &result);
    if (cgb == nullptr) {
      char message[80];
      std::snprintf(message, sizeof(message), "Game Boy Color init failed (%d)", result);
      showError(message);
      return false;
    }
    // The CGB context owns this cartridge RAM, so cleanup() must not free it.
    cartRamSize = walnut_cgb_save_size(cgb);
    cartRam = walnut_cgb_save_ram(cgb);
  } else {
    gb = static_cast<gb_s*>(std::calloc(1, sizeof(gb_s)));
    if (gb == nullptr) {
      showError("Not enough memory for the emulator");
      return false;
    }
    const enum gb_init_error_e initResult = gb_init(gb, &GameBoyActivity::romRead, &GameBoyActivity::cartRamRead,
                                                    &GameBoyActivity::cartRamWrite, &GameBoyActivity::fatalError, this);
    if (initResult != GB_INIT_NO_ERROR) {
      showError(initErrorString(static_cast<int>(initResult)));
      return false;
    }
    size_t saveSize = 0;
    if (gb_get_save_size_s(gb, &saveSize) < 0) {
      showError("Unknown cartridge RAM size");
      return false;
    }
    if (saveSize > 0) {
      cartRam = static_cast<uint8_t*>(bigAlloc(saveSize));
      if (cartRam == nullptr) {
        showError("Not enough memory for the save RAM");
        return false;
      }
      std::memset(cartRam, 0, saveSize);
      cartRamSize = saveSize;
    }
  }

  frameBuffers[0] = static_cast<uint8_t*>(bigAlloc(kFrameBytes));
  frameBuffers[1] = static_cast<uint8_t*>(bigAlloc(kFrameBytes));
  if (frameBuffers[0] == nullptr || frameBuffers[1] == nullptr) {
    showError("Not enough memory for the Game Boy screen");
    return false;
  }
  std::memset(frameBuffers[0], 0, kFrameBytes);
  std::memset(frameBuffers[1], 0, kFrameBytes);
  writeFrame = 0;
  readyFrame.store(0xFF, std::memory_order_release);
  renderFrame.store(0xFF, std::memory_order_release);

  // Walnut-CGB installs its line callback in walnut_cgb_create().
  if (!useWalnutCgb) gb_init_lcd(gb, &GameBoyActivity::lcdDrawLine);
  return true;
}

const char* GameBoyActivity::slotFile(const gb::SaveSlot slot, const SlotFile which) const {
  const bool autoSlot = slot == gb::SaveSlot::Auto;
  switch (which) {
    case SlotFile::Temp:
      return autoSlot ? autoTempSavePath : tempSavePath;
    case SlotFile::Backup:
      return autoSlot ? autoBackupSavePath : backupSavePath;
    case SlotFile::Main:
      break;
  }
  return autoSlot ? autoSavePath : savePath;
}

const char* GameBoyActivity::resolveSlot(const gb::SaveSlot slot) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // A write interrupted between its renames leaves no slot file but a temp or
  // a backup that holds the game; gb::saveSourceFor says which. Only when none
  // of the three is there is the slot empty.
  const char* mainPath = slotFile(slot, SlotFile::Main);
  const char* temp = slotFile(slot, SlotFile::Temp);
  const char* backup = slotFile(slot, SlotFile::Backup);
  const bool mainExists = Storage.exists(mainPath);
  bool tempComplete = false;
  if (!mainExists && Storage.exists(temp)) {
    HalFile file;
    tempComplete = Storage.openFileForRead(TAG, temp, file) && file.size() >= cartRamSize;
  }
  const bool backupExists = !mainExists && Storage.exists(backup);
  const char* from = nullptr;
  switch (gb::saveSourceFor(mainExists, tempComplete, backupExists)) {
    case gb::SaveSource::None:
      return nullptr;
    case gb::SaveSource::Main:
      return mainPath;
    case gb::SaveSource::Temp:
      from = temp;
      break;
    case gb::SaveSource::Backup:
      from = backup;
      break;
  }
  LOG_ERR(TAG, "Slot file missing; recovering the interrupted save from %s", from);
  // Put it back where the slot belongs, so the next write stages it as the
  // backup instead of leaving it beside a new file. If the rename fails, read
  // it where it is: the game still starts from the player's data.
  return Storage.rename(from, mainPath) ? mainPath : from;
#else
  (void)slot;
  return nullptr;
#endif
}

bool GameBoyActivity::slotFilesMatch(const char* a, const char* b) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Only the bytes the cartridge uses are compared. Anything unreadable counts
  // as different, so the player is asked rather than a slot picked silently.
  HalFile fa;
  HalFile fb;
  if (!Storage.openFileForRead(TAG, a, fa) || !Storage.openFileForRead(TAG, b, fb)) return false;
  uint8_t bufA[256];
  uint8_t bufB[256];
  size_t done = 0;
  while (done < cartRamSize) {
    const size_t want = std::min(sizeof(bufA), cartRamSize - done);
    if (fa.read(bufA, want) != static_cast<int>(want) || fb.read(bufB, want) != static_cast<int>(want)) return false;
    if (std::memcmp(bufA, bufB, want) != 0) return false;
    done += want;
  }
  return true;
#else
  (void)a;
  (void)b;
  return false;
#endif
}

bool GameBoyActivity::readSlot(const char* path) {
  if (path == nullptr || cartRam == nullptr) return true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // An existing file that cannot be opened or read is not a new game:
  // starting from zeros and later overwriting it would destroy the player's
  // save on a transient SD error.
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file)) {
    showError("Unable to read the save file");
    return false;
  }
  size_t offset = 0;
  while (offset < cartRamSize) {
    const int got = file.read(cartRam + offset, cartRamSize - offset);
    if (got <= 0) break;
    offset += static_cast<size_t>(got);
  }
  LOG_INF(TAG, "Loaded save %s: %u/%u bytes", path, static_cast<unsigned>(offset), static_cast<unsigned>(cartRamSize));
  if (offset != cartRamSize) {
    showError("The save file is incomplete");
    return false;
  }
#endif
  return true;
}

void GameBoyActivity::loadSlotRecord() {
  slotRecord = gb::SlotRecord{};
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Missing or unreadable only costs the "newer" hint: both slots then count
  // as unstamped and SAVE is offered first.
  HalFile file;
  if (!Storage.exists(slotRecordPath) || !Storage.openFileForRead(TAG, slotRecordPath, file)) return;
  uint8_t bytes[gb::kSlotRecordBytes] = {};
  const int got = file.read(bytes, sizeof(bytes));
  if (got <= 0 || !gb::unpackSlotRecord(bytes, static_cast<size_t>(got), slotRecord)) {
    LOG_ERR(TAG, "Ignoring an unreadable slot record: %s", slotRecordPath);
  }
#endif
}

void GameBoyActivity::formatSlotTime(const gb::SaveSlot slot, char* out, const size_t outSize) const {
  if (out == nullptr || outSize == 0) return;
  out[0] = '\0';
  const uint32_t when = slotRecord.slot[gb::slotIndex(slot)].time;
  if (!gb::saveTimeIsPlausible(when)) return;
  static constexpr const char* kMonths[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                              "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  const time_t t = static_cast<time_t>(when);
  struct tm parts = {};
  if (localtime_r(&t, &parts) == nullptr || parts.tm_mon < 0 || parts.tm_mon > 11) return;
  std::snprintf(out, outSize, "%s %d, %02d:%02d", kMonths[parts.tm_mon], parts.tm_mday, parts.tm_hour, parts.tm_min);
}

bool GameBoyActivity::saveCartRam(const gb::SaveSlot slot) {
  // The menu Save runs on the main task while the emulator task autosaves:
  // without the mutex, two interleaved write-temp / stage-old / promote
  // sequences could promote a half-written temp file. Everything inside is
  // bounded (one save's SD I/O), so no path stalls waiting on it.
  if (saveMutex != nullptr) {
    xSemaphoreTake(saveMutex, portMAX_DELAY);
    const bool ok = writeSaveCartRam(slot);
    xSemaphoreGive(saveMutex);
    return ok;
  }
  // onEnter() creates this; null means creation failed, not "nothing to save".
  LOG_ERR(TAG, "Save skipped: save mutex unavailable");
  return false;
}

bool GameBoyActivity::writeSaveCartRam(const gb::SaveSlot slot) {
  // A CGB game always writes: its cartridge RAM lives inside the core and
  // nothing here sees the individual writes that would mark a slot dirty.
  if (!slotDirty[gb::slotIndex(slot)] && !useWalnutCgb) return true;
  if (cartRamSize == 0 || cartRam == nullptr || rom == nullptr || !batteryBacked) return true;
  const char* path = slotFile(slot, SlotFile::Main);

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  const char* tempPath = slotFile(slot, SlotFile::Temp);
  const char* backupPath = slotFile(slot, SlotFile::Backup);
  // Temp, then keep the old one as a backup, then promote. The backup is what
  // makes a failed promote recoverable instead of losing the save, and
  // resolveSlot() is what reads it back after a power cut between the renames.
  bool written = false;
  {
    HalFile file;
    if (!Storage.openFileForWrite(TAG, tempPath, file)) {
      LOG_ERR(TAG, "Unable to open the save temp file: %s", tempPath);
      return false;
    }
    written = file.write(cartRam, cartRamSize) == cartRamSize;
    file.flush();
  }
  if (!written) {
    Storage.remove(tempPath);
    LOG_ERR(TAG, "Save write failed: %s", tempPath);
    return false;
  }

  const bool hadExisting = Storage.exists(path);
  if (hadExisting) {
    Storage.remove(backupPath);
    if (!Storage.rename(path, backupPath)) {
      Storage.remove(tempPath);
      LOG_ERR(TAG, "Could not stage the previous save");
      return false;
    }
  }
  if (!Storage.rename(tempPath, path)) {
    if (hadExisting) Storage.rename(backupPath, path);
    Storage.remove(tempPath);
    LOG_ERR(TAG, "Could not commit the save: %s", path);
    return false;
  }
  if (hadExisting) Storage.remove(backupPath);

  // The slot is written; now say it is the newer one. Failing here only loses
  // the "newer" hint on the picker, never the save.
  gb::stampSlot(slotRecord, slot, static_cast<uint32_t>(std::time(nullptr)));
  uint8_t record[gb::kSlotRecordBytes];
  gb::packSlotRecord(slotRecord, record);
  bool recorded = false;
  {
    HalFile file;
    if (Storage.openFileForWrite(TAG, slotRecordPath, file)) {
      recorded = file.write(record, sizeof(record)) == sizeof(record);
      file.flush();
    }
  }
  if (!recorded) LOG_ERR(TAG, "Could not update the slot record: %s", slotRecordPath);
#endif
  slotDirty[gb::slotIndex(slot)] = false;
  // The menu's SAVED badge is about the player's own slot.
  if (slot == gb::SaveSlot::Save) savedRecently = true;
  LOG_INF(TAG, "Saved %s: %s", slot == gb::SaveSlot::Auto ? "AUTO-SAVE" : "SAVE", path);
  return true;
}

void GameBoyActivity::cleanup() {
  if (cgb != nullptr) {
    walnut_cgb_destroy(cgb);
    cgb = nullptr;
    // That pointer belonged to the CGB context, so it must not be freed here.
    cartRam = nullptr;
    cartRamSize = 0;
  }
  if (gb != nullptr) {
    std::free(gb);
    gb = nullptr;
  }
  if (rom != nullptr) {
    bigFree(rom);
    rom = nullptr;
  }
  if (cartRam != nullptr) {
    bigFree(cartRam);
    cartRam = nullptr;
  }
  for (auto*& buffer : frameBuffers) {
    if (buffer != nullptr) bigFree(buffer);
    buffer = nullptr;
  }
  writeFrame = 0;
  readyFrame.store(0xFF, std::memory_order_release);
  renderFrame.store(0xFF, std::memory_order_release);
  romSize = 0;
  cartRamSize = 0;
  batteryBacked = false;
  physicalJoypadMask = 0;
  touchJoypadMask = 0;
  activeTouch = TouchControl::None;
  for (bool& dirty : slotDirty) dirty = false;
  for (const char*& source : slotSource) source = nullptr;
  choosingSlot = false;
}

void GameBoyActivity::showError(const char* message) {
  if (!fatal.load(std::memory_order_acquire)) {
    // A load failure runs on the main task before any emulator exists: put the
    // panel back to stock here. A core crash runs on the emulator task, which
    // must not take the RenderLock (the exiting path already holds it); those
    // exits restore stock themselves (goTo's leaveGameScreen, onExit, sleep).
    turbo.onCrash();
    applyTurboToDisplay();
  }
  std::snprintf(error, sizeof(error), "%s", message != nullptr ? message : "Game Boy error");
  running.store(false, std::memory_order_release);
  displayDue.store(true, std::memory_order_release);
  requestUpdate();
}

// After a core fatal the emulator task must not return into the core: both
// end their error paths in __builtin_unreachable(), and returning is UB.
// This runs on the emulator task itself, inside the fatal path, so the run
// loop is already exited for good; park here, inert, until stopEmuTask()
// (from stopGame, sleep or onExit) ends the task; cleanup() then frees the
// cores of a task that can no longer touch them.
void GameBoyActivity::parkAfterFatal() {
  emuStopped.store(true, std::memory_order_release);
#ifdef SIMULATOR
  // The shim's vTaskDelete(nullptr) is a no-op and the thread cannot delete
  // itself; stopEmuTask() detaches it by handle. Park so control never
  // returns into the core.
  for (;;) vTaskDelay(1000);
#else
  vTaskDelete(nullptr);  // deletes this task; the stack is reclaimed here
  // vTaskDelete is not declared [[noreturn]], so park past it: the task can
  // never run this, but neither the compiler nor the caller may see a return.
  for (;;) vTaskDelay(portMAX_DELAY);
#endif
}

// --- the emulator task -----------------------------------------------------

void GameBoyActivity::startEmuTask() {
  emuRun.store(true, std::memory_order_release);
  emuStopped.store(false, std::memory_order_release);
  // CPU 0: sharing CPU 1 with the render task slowed the e-ink SPI streaming
  // roughly threefold in Ink-boy's measurements.
  if (xTaskCreatePinnedToCore(&GameBoyActivity::emuTaskEntry, "GameBoyEmu", 12288, this, 1, &emuTask, 0) != pdPASS) {
    LOG_ERR(TAG, "Could not start the emulator task");
    emuTask = nullptr;
    emuRun.store(false, std::memory_order_release);
    emuStopped.store(true, std::memory_order_release);
    showError("Could not start the emulator");
  }
}

void GameBoyActivity::stopEmuTask() {
  if (emuTask == nullptr) return;
  emuRun.store(false, std::memory_order_release);
  const unsigned long start = millis();
  while (!emuStopped.load(std::memory_order_acquire) && millis() - start < 1000) delay(1);
  if (!emuStopped.load(std::memory_order_acquire)) LOG_ERR(TAG, "Emulator task did not stop in time");
#ifdef SIMULATOR
  vTaskDelete(emuTask);  // the host thread has returned; release its handle
#endif
  emuTask = nullptr;
}

void GameBoyActivity::emuTaskEntry(void* arg) {
  auto* self = static_cast<GameBoyActivity*>(arg);
  self->emuTaskLoop();
  self->emuStopped.store(true, std::memory_order_release);
#ifndef SIMULATOR
  vTaskDelete(nullptr);
#endif
}

void GameBoyActivity::emuTaskLoop() {
  while (emuRun.load(std::memory_order_acquire)) {
    const uint64_t nowUs = nowMicros();
    runEmulation(nowUs);

    // The periodic cleaning refresh. KEPT even though the fast-refresh paths
    // are gone: PLAN.md says so, and on a panel taking a differential refresh
    // every quarter second the ghosting accumulates either way.
    if (nowUs >= nextCleanUs) {
      nextCleanUs = nowUs + kCleanPeriodUs;
      fullRefreshDue.store(true, std::memory_order_release);
    }

    if (nowUs >= nextAutosaveUs) {
      nextAutosaveUs = nowUs + kAutosavePeriodUs;
      if ((slotDirty[gb::slotIndex(gb::SaveSlot::Auto)] || useWalnutCgb) && !saveCartRam(gb::SaveSlot::Auto)) {
        LOG_ERR(TAG, "Autosave failed: %s", autoSavePath);
      }
    }

    // Let CPU 0's idle task and its watchdog run between frames.
    delay(1);
  }
}

void GameBoyActivity::runEmulation(const uint64_t nowUs) {
  // A fatal or a stopGame set running=false: the cores must not run again
  // against state the main task may already be tearing down.
  if (!running.load(std::memory_order_acquire)) return;
  // The chrome is up: keep the clock from accumulating a backlog while the
  // reader is in the menu.
  if (emuPaused.load(std::memory_order_acquire)) {
    nextFrameUs = nowUs;
    return;
  }
  if (gb == nullptr && cgb == nullptr) return;
  if (nextFrameUs == 0) nextFrameUs = nowUs;

  uint8_t ran = 0;
  while (nowUs >= nextFrameUs && ran < kMaxCatchUpFrames) {
    // Do not start a frame in either buffer while the render task owns it, and
    // do not overwrite the newest completed frame before it has been consumed.
    // With two buffers this is a lock-free handoff.
    const uint8_t pending = readyFrame.load(std::memory_order_acquire);
    const uint8_t rendering = renderFrame.load(std::memory_order_acquire);
    if (writeFrame == pending || writeFrame == rendering) break;

    if (useWalnutCgb) {
      walnut_cgb_run_frame_ex(cgb, 1);
    } else {
      gb_run_frame(gb);
    }
    publishCompletedFrame();
    nextFrameUs += kFramePeriodUs;
    ++ran;
  }
  // Too far behind to catch up: resynchronise rather than accumulating an
  // unbounded debt the emulator can never pay off.
  if (ran == kMaxCatchUpFrames && nowUs >= nextFrameUs) nextFrameUs = nowUs + kFramePeriodUs;
}

void GameBoyActivity::publishCompletedFrame() {
  readyFrame.store(writeFrame, std::memory_order_release);
  writeFrame ^= 1u;
}

// Marks the frame drawGameFrame() copied as consumed and lets the emulator
// write into it again.
void GameBoyActivity::releaseRenderedFrame() {
  const uint8_t claimed = renderFrame.load(std::memory_order_acquire);
  if (claimed > 1) return;
  uint8_t expected = claimed;
  readyFrame.compare_exchange_strong(expected, static_cast<uint8_t>(0xFF), std::memory_order_acq_rel,
                                     std::memory_order_acquire);
  renderFrame.store(0xFF, std::memory_order_release);
}

// --- layout ----------------------------------------------------------------

void GameBoyActivity::applyLayoutFromSettings() {
  portrait = settings.layout == 0;
  renderer.setOrientation(portrait ? GfxRenderer::Portrait : GfxRenderer::LandscapeCounterClockwise);
  setLayout();
}

void GameBoyActivity::addControl(const TouchControl control, const int x, const int y, const int w, const int h,
                                 const char* label) {
  if (controlCount >= kMaxControls) return;
  controls[controlCount++] = {control, x, y, w, h, label};
}

void GameBoyActivity::setLayout() {
  const int screenW = renderer.getScreenWidth();
  const int screenH = renderer.getScreenHeight();
  controlCount = 0;

  if (portrait) {
    // 480x800: the game fills the width on top (gameY a multiple of 8, which
    // drawGameFramePortrait() requires), the D-pad and B/A below it as on the
    // handheld, then a row of SELECT, START and MENU.
    scale = std::max(1, std::min(kMaxScale, screenW / kGameWidth));
    gameW = kGameWidth * scale;
    gameH = kGameHeight * scale;
    gameX = (screenW - gameW) / 2;
    gameY = 40;
    titleX = 8;
    titleY = 10;

    const int padY = gameY + gameH + 24;
    const int pad = 64;
    const int padX = 14;
    addControl(TouchControl::Up, padX + pad, padY, pad, pad, "U");
    addControl(TouchControl::Left, padX, padY + pad, pad, pad, "L");
    addControl(TouchControl::Right, padX + 2 * pad, padY + pad, pad, pad, "R");
    addControl(TouchControl::Down, padX + pad, padY + 2 * pad, pad, pad, "D");
    const int ab = 80;
    addControl(TouchControl::A, screenW - 20 - ab, padY + 24, ab, ab, "A");
    addControl(TouchControl::B, screenW - 36 - 2 * ab, padY + 24 + ab * 3 / 4, ab, ab, "B");

    const int rowH = 52;
    const int rowY = screenH - 12 - rowH;
    const int rowW = (screenW - 8 - 2 * kTouchGap) / 3;
    const TouchControl row[] = {TouchControl::Select, TouchControl::Start, TouchControl::Menu};
    const char* labels[] = {"SEL", "START", "MENU"};
    for (int i = 0; i < 3; ++i) {
      addControl(row[i], 4 + i * (rowW + kTouchGap), rowY, rowW, rowH, labels[i]);
    }
    return;
  }

  // 800x480: the game in the middle, the D-pad on the left, B/A, SELECT/START
  // and MENU on the right.
  const int availableH = std::max(kGameHeight, screenH - 48);
  scale = std::min({kMaxScale, std::max(kGameWidth, screenW) / kGameWidth, availableH / kGameHeight});
  scale = std::max(1, scale);
  gameW = kGameWidth * scale;
  gameH = kGameHeight * scale;
  gameX = (screenW - gameW) / 2;
  gameY = std::max(0, (screenH - gameH) / 2);
  titleX = 6;
  titleY = 18;

  const int leftW = gameX;
  const int panelY = gameY + 120;
  const int centerX = leftW / 2;
  addControl(TouchControl::Up, centerX - 35, panelY, 70, 58, "U");
  addControl(TouchControl::Down, centerX - 35, panelY + 140, 70, 58, "D");
  addControl(TouchControl::Left, 10, panelY + 58, 60, 82, "L");
  addControl(TouchControl::Right, leftW - 70, panelY + 58, 60, 82, "R");

  const int rightX = gameX + gameW;
  const int rightW = screenW - rightX;
  const int buttonW = std::min(70, std::max(48, (rightW - kTouchGap) / 2));
  const int firstX = rightX + 4;
  const int secondX = firstX + buttonW + kTouchGap;
  addControl(TouchControl::B, firstX, panelY, buttonW, 70, "B");
  addControl(TouchControl::A, secondX, panelY, buttonW, 70, "A");
  addControl(TouchControl::Select, firstX, gameY + 275, buttonW, 52, "SEL");
  addControl(TouchControl::Start, secondX, gameY + 275, buttonW, 52, "START");
  addControl(TouchControl::Menu, rightX + 4, gameY + gameH - 52, rightW - 8, 48, "MENU");
}

// --- input -----------------------------------------------------------------

uint8_t GameBoyActivity::joypadBitForTouch(const TouchControl control) {
  switch (control) {
    case TouchControl::Up:
      return JOYPAD_UP;
    case TouchControl::Down:
      return JOYPAD_DOWN;
    case TouchControl::Left:
      return JOYPAD_LEFT;
    case TouchControl::Right:
      return JOYPAD_RIGHT;
    case TouchControl::A:
      return JOYPAD_A;
    case TouchControl::B:
      return JOYPAD_B;
    case TouchControl::Select:
      return JOYPAD_SELECT;
    case TouchControl::Start:
      return JOYPAD_START;
    default:
      return 0;
  }
}

// The two side keys are A and B, swappable in settings. PLAN.md: "the side keys
// map to A/B by default and can be changed in settings". They are the only
// physical keys on the X4 Pro, so they are the only way to hold a button while
// a finger is on the D-pad -- which is why they get A and B rather than
// Start/Select.
uint8_t GameBoyActivity::joypadBitForButton(const MappedInputManager::Button button) const {
  switch (button) {
    case MappedInputManager::Button::Up:
      return settings.sideKeysSwapped != 0 ? JOYPAD_B : JOYPAD_A;
    case MappedInputManager::Button::Down:
      return settings.sideKeysSwapped != 0 ? JOYPAD_A : JOYPAD_B;
    default:
      return 0;
  }
}

void GameBoyActivity::applyJoypad() {
  // The cores take an ACTIVE-LOW mask: a cleared bit is a pressed button.
  // Three sources at once (PLAN.md task 6): the side keys, a finger, and a
  // BLE pad -- the merge is OR, so all three work together.
  const uint8_t activeLow = static_cast<uint8_t>(~(physicalJoypadMask | touchJoypadMask | gamepadJoypadMask));
  if (useWalnutCgb && cgb != nullptr) {
    walnut_cgb_set_joypad(cgb, activeLow);
  } else if (gb != nullptr) {
    gb->direct.joypad = activeLow;
  }
}

GameBoyActivity::TouchControl GameBoyActivity::hitTestTouch(const int x, const int y) const {
  for (size_t i = 0; i < controlCount; ++i) {
    const ControlButton& c = controls[i];
    if (hitRect(x, y, c.x, c.y, c.w, c.h)) return c.control;
  }
  return TouchControl::None;
}

void GameBoyActivity::updateTouch(const int x, const int y) {
  if (settings.touchControls == 0) return;
  const TouchControl control = hitTestTouch(x, y);
  if (control == TouchControl::Menu) {
    menuRequested = true;
    return;
  }
  if (control == activeTouch) return;
  activeTouch = control;
  touchJoypadMask = joypadBitForTouch(control);
  applyJoypad();
}

void GameBoyActivity::handleGameInput() {
  using Button = MappedInputManager::Button;
  const Button keys[] = {Button::Up, Button::Down};
  uint8_t nextPhysical = 0;
  for (const Button button : keys) {
    if (mappedInput.isPressed(button)) nextPhysical |= joypadBitForButton(button);
  }
  if (nextPhysical != physicalJoypadMask) {
    physicalJoypadMask = nextPhysical;
    applyJoypad();
  }

  handleGamepadReport();

  if (settings.touchControls == 0) {
    if (touchJoypadMask != 0 || activeTouch != TouchControl::None) {
      activeTouch = TouchControl::None;
      touchJoypadMask = 0;
      applyJoypad();
    }
    // With the on-screen pad hidden there is no MENU button to press, and a
    // player with no Back key (or a swipe that the emulator cannot make) was
    // stuck in the game. Any tap opens the menu instead; nothing else on this
    // screen takes a tap.
    int tx = 0;
    int ty = 0;
    if (mappedInput.wasScreenTapped(tx, ty)) menuRequested = true;
    return;
  }

  // Single contact. Ink-boy additionally reads two so B+A can be held
  // together; this fork's MappedInputManager exposes no multi-touch accessor
  // and adding one is an SDK change plus two seams. See the header.
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTouchDown(x, y)) updateTouch(x, y);
  if (mappedInput.isScreenTouchHeld(x, y)) {
    updateTouch(x, y);
  } else if (mappedInput.wasScreenTouchReleased()) {
    activeTouch = TouchControl::None;
    touchJoypadMask = 0;
    applyJoypad();
  }
}

void GameBoyActivity::handleGamepadReport() {
  freeink::GamepadState state;
  if (!bleturner::popGamepadState(state)) {
    // popGamepadState answers false both for "nothing new" and "the pad is not
    // connected". On a link drop nothing else clears the mask, so the last
    // frame's levels would stick -- the emulator would see B held forever.
    if (gamepadJoypadMask != 0 && !bleturner::gamepadLinked()) {
      gamepadJoypadMask = 0;
      applyJoypad();
    }
    return;
  }
  // The pad's mapping: its stored one, or the built-in default for its name --
  // mapFor() is also what the Controllers screen displays, so play and screen
  // cannot disagree about what the pad is doing.
  const gameboy::ControllerMap map = controllerStore.mapFor(lastPadAddr, lastPadName, nullptr);
  const uint8_t next = joypadBitsForPad(gb::fromGamepad(map, state, kPadDeadzone));
  if (next != gamepadJoypadMask) {
    gamepadJoypadMask = next;
    applyJoypad();
  }
  // The same reports also arrive as button edges: drain them, or the port's
  // raw ring fills with frames nobody routes.
  bleturner::Event edge;
  while (bleturner::pollEvent(edge)) {
  }
}

// --- BLE gamepad: the Controllers screen -------------------------------------

void GameBoyActivity::connectRememberedPad() {
  if (!settings.bluetoothEnabled) return;
  // No pad chosen yet this session: the store's first entry. remember() keeps
  // the store ordered by pairing, so entry 0 is the oldest pad still known --
  // good enough for a device with one player.
  if (lastPadAddr[0] == '\0' && controllerStore.count() > 0) {
    const auto& entry = controllerStore.at(0);
    std::snprintf(lastPadAddr, sizeof(lastPadAddr), "%s", entry.addr);
    std::snprintf(lastPadName, sizeof(lastPadName), "%s", entry.name);
  }
  if (lastPadAddr[0] == '\0') return;
  if (!bleturner::gamepadLeaseHeld() && !bleturner::takeRadioForGamepad()) {
    LOG_ERR(TAG, "Radio refused for the gamepad (heap)");
    return;
  }
  if (!bleturner::connectGamepad(lastPadAddr)) LOG_ERR(TAG, "Gamepad connect refused: %s", lastPadAddr);
}

void GameBoyActivity::pumpControllers() {
  const uint32_t now = millis();
  if (now - lastControllersPollMs < 250) return;
  lastControllersPollMs = now;

  const auto st = bleturner::status();

  // Retry a pad that dropped mid-session, whichever screen is up -- but never
  // over a scan in flight, which owns the radio's attention, and never over a
  // connect already dialling: re-dialling one stops it, and the stop busy-waits
  // this (the main) loop for up to the connect timeout before it returns.
  if (!st.connected && !st.scanning && !st.connecting && lastPadAddr[0] != '\0' && bleturner::gamepadLeaseHeld() &&
      settings.bluetoothEnabled && now >= nextPadRetryMs) {
    nextPadRetryMs = now + kPadReconnectMs;
    (void)bleturner::connectGamepad(lastPadAddr);
  }

  // The learner drinks the pad's reports one frame at a time.
  if (controllersView == gbui::ControllerView::Map && learner.running()) {
    freeink::GamepadState state;
    while (bleturner::popGamepadState(state)) {
      if (learner.offer(state.buttons)) requestUpdate();
    }
    if (learner.done() && st.connected) {
      const auto peer = bleturner::linked();
      std::snprintf(lastPadAddr, sizeof(lastPadAddr), "%s", peer.addr);
      std::snprintf(lastPadName, sizeof(lastPadName), "%s", peer.name);
      if (controllerStore.remember(peer.addr, peer.name, learner.result())) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
        (void)controllerStore.save();
#endif
        LOG_INF(TAG, "Saved mapping for %s", peer.addr);
      }
      requestUpdate();
    }
  } else {
    // Not learning: keep the level state from piling up.
    freeink::GamepadState state;
    while (bleturner::popGamepadState(state)) {
    }
  }

  // The signature decides whether anything changed enough to repaint an e-ink
  // panel: the radio's state, the scan list and the learner's question.
  char failure[40] = {};
  const bool hasFailure = bleturner::takeConnectFailure(failure, sizeof(failure));
  const uint32_t signature =
      (st.running ? 1u : 0u) | (st.scanning ? 2u : 0u) | (st.connected ? 4u : 0u) | (st.connecting ? 8u : 0u) |
      (bleturner::gamepadLeaseHeld() ? 16u : 0u) | (hasFailure ? 32u : 0u) |
      static_cast<uint32_t>(bleturner::foundCount()) << 8 | static_cast<uint32_t>(controllerStore.count()) << 12 |
      static_cast<uint32_t>(learner.running() ? static_cast<int>(learner.asking()) + 1 : 0) << 16;
  if (signature == controllersSignature) return;
  controllersSignature = signature;
  if (hasFailure) {
    std::snprintf(controllersStatus, sizeof(controllersStatus), "%s", failure);
  } else if (!bleturner::gamepadLeaseHeld() || !st.running) {
    std::snprintf(controllersStatus, sizeof(controllersStatus), "RADIO UNAVAILABLE");
  } else if (st.connected) {
    const auto peer = bleturner::linked();
    std::snprintf(controllersStatus, sizeof(controllersStatus), "%s", peer.name[0] != '\0' ? peer.name : peer.addr);
  } else if (st.connecting) {
    std::snprintf(controllersStatus, sizeof(controllersStatus), "CONNECTING...");
  } else if (st.scanning) {
    std::snprintf(controllersStatus, sizeof(controllersStatus), "SCANNING...");
  } else {
    controllersStatus[0] = '\0';
  }
  requestUpdate();
}

void GameBoyActivity::fillControllersModel(gbui::ControllersModel& model) {
  model.view = controllersView;
  model.selected = controllersSelected;
  model.status = controllersStatus[0] != '\0' ? controllersStatus : nullptr;
  model.gamepadOn = settings.bluetoothEnabled != 0;
  model.store = &controllerStore;

  const auto st = bleturner::status();
  model.connectedGamepad = st.connected && bleturner::gamepadLinked();
  if (model.connectedGamepad) {
    const auto peer = bleturner::linked();
    std::snprintf(lastPadAddr, sizeof(lastPadAddr), "%s", peer.addr);
    if (peer.name[0] != '\0') std::snprintf(lastPadName, sizeof(lastPadName), "%s", peer.name);
  }
  if (st.connected && !model.connectedGamepad) {
    model.mapRowHint = "CONNECTED DEVICE IS NOT A GAMEPAD";
  } else if (!st.connected) {
    model.mapRowHint = "NOT CONNECTED";
  }

  // The scan list, copied out of the stack's buffers once per repaint.
  if (controllersView == gbui::ControllerView::Scan) {
    model.scanning = st.scanning;
    const uint8_t found = st.running ? bleturner::foundCount() : 0;
    for (uint8_t i = 0; i < found && i < kMaxFoundPads; ++i) {
      const auto peer = bleturner::found(i);
      std::snprintf(foundAddrs[i], sizeof(foundAddrs[i]), "%s", peer.addr);
      std::snprintf(foundNames[i], sizeof(foundNames[i]), "%s", peer.name);
      foundRowLabels[i] = foundNames[i][0] != '\0' ? foundNames[i] : foundAddrs[i];
    }
    model.found = foundRowLabels;
    model.foundCount = found > kMaxFoundPads ? kMaxFoundPads : found;
  }

  if (controllersView == gbui::ControllerView::Map) {
    model.learning = learner.running();
    model.asking = learner.running() ? gbInputLabel(learner.asking()) : nullptr;
    const bool stored = controllerStore.find(lastPadAddr) != nullptr;
    const gameboy::ControllerMap map =
        stored ? controllerStore.find(lastPadAddr)->map : gameboy::defaultMapFor(lastPadName, nullptr);
    model.learnedLabel = lastPadName[0] != '\0' ? lastPadName : lastPadAddr;
    for (size_t i = 0; i < gameboy::kGbInputs; ++i) {
      const auto input = static_cast<gameboy::GbInput>(i);
      model.rows[i].input = gbInputLabel(input);
      if (learner.running() && learner.asking() == input) {
        model.rows[i].value = "PRESS IT";
      } else if (map.at(input) != gameboy::kUnmapped) {
        static char values[gameboy::kGbInputs][12];
        std::snprintf(values[i], sizeof(values[i]), "BUTTON %u", static_cast<unsigned>(map.at(input)) + 1);
        model.rows[i].value = values[i];
      } else {
        model.rows[i].value = "NOT SET";
      }
    }
    // The learner also asks for the directions only when the pad has no other
    // way to drive a D-pad.
    const auto shape = bleturner::gamepadShape();
    model.withDirections = learner.running() ? !shape.hat && !shape.axes : false;
  }
}

void GameBoyActivity::activateControllersRow(const int index) {
  if (index < 0) return;
  controllersSelected = index;

  if (controllersView == gbui::ControllerView::Menu) {
    if (index == 0) {
      // The GAMEPAD toggle.
      settings.bluetoothEnabled = settings.bluetoothEnabled != 0 ? 0 : 1;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
      (void)gb::save(settings, settingsAreColour);
#endif
      if (settings.bluetoothEnabled) {
        if (!bleturner::gamepadLeaseHeld()) (void)bleturner::takeRadioForGamepad();
      } else {
        bleturner::disconnect();
        gamepadJoypadMask = 0;
        applyJoypad();
      }
      controllersSignature = 0;
      requestUpdate();
      return;
    }
    if (index == 1) {
      controllersView = gbui::ControllerView::Scan;
      controllersSelected = -1;
      bleturner::scan(kScanMs);
      controllersSignature = 0;
      requestUpdate();
      return;
    }
    if (index == 2) {
      controllersView = gbui::ControllerView::Map;
      controllersSelected = -1;
      controllersSignature = 0;
      requestUpdate();
      return;
    }
    // FORGET, for each stored pad.
    const size_t which = static_cast<size_t>(index - 3);
    if (which < controllerStore.count()) {
      char addr[gameboy::kAddrBytes];
      std::snprintf(addr, sizeof(addr), "%s", controllerStore.at(which).addr);
      const auto st = bleturner::status();
      const bool forgetsLinked = st.connected && strcmp(bleturner::linked().addr, addr) == 0;
      // The radio's bond AND the mapping go together: one without the other
      // is either a row that cannot reconnect or a connection with no mapping.
      // Forget drops the bond, not the live link; close that too, or the pad
      // keeps playing through mapFor()'s default fallback.
      (void)bleturner::forget(addr);
      (void)controllerStore.forget(addr);
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
      (void)controllerStore.save();
#endif
      if (forgetsLinked) {
        bleturner::disconnect();
        gamepadJoypadMask = 0;
        applyJoypad();
      }
      if (forgetsLinked || strcmp(lastPadAddr, addr) == 0) {
        lastPadAddr[0] = '\0';
        lastPadName[0] = '\0';
      }
      controllersSignature = 0;
      requestUpdate();
    }
    return;
  }

  if (controllersView == gbui::ControllerView::Scan) {
    if (index == 0) {
      bleturner::scan(bleturner::status().scanning ? 0 : kScanMs);
      controllersSignature = 0;
      requestUpdate();
      return;
    }
    const uint8_t which = static_cast<uint8_t>(index - 1);
    if (which < kMaxFoundPads && foundAddrs[which][0] != '\0') {
      bleturner::scan(0);
      std::snprintf(lastPadAddr, sizeof(lastPadAddr), "%s", foundAddrs[which]);
      std::snprintf(lastPadName, sizeof(lastPadName), "%s", foundNames[which]);
      // connectGamepad pairs (the stack encrypts and bonds) WITHOUT touching
      // the page turner's chosen remote, which pair()+service() would.
      if (bleturner::connectGamepad(foundAddrs[which])) {
        const char* label = nullptr;
        if (controllerStore.find(foundAddrs[which]) == nullptr) {
          (void)controllerStore.remember(foundAddrs[which], foundNames[which],
                                         gameboy::defaultMapFor(foundNames[which], &label));
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
          (void)controllerStore.save();
#endif
        }
        LOG_INF(TAG, "Pairing %s (%s default mapping)", foundAddrs[which], label != nullptr ? label : "no");
        controllersView = gbui::ControllerView::Menu;
      }
      controllersSelected = -1;
      controllersSignature = 0;
      requestUpdate();
    }
    return;
  }

  if (controllersView == gbui::ControllerView::Map && index == 0 && !learner.running()) {
    bleturner::Event stale;
    while (bleturner::pollEvent(stale)) {
    }
    freeink::GamepadState staleState;
    while (bleturner::popGamepadState(staleState)) {
    }
    // A pad with neither hat nor axes needs its directions as buttons.
    const auto shape = bleturner::gamepadShape();
    learner.start(!shape.hat && !shape.axes);
    controllersSignature = 0;
    requestUpdate();
  }
}

void GameBoyActivity::closeControllers() {
  if (learner.running()) learner.cancel();
  if (bleturner::status().scanning) bleturner::scan(0);
  // Keep the radio while a pad is linked or a game is live: the next screen
  // may be the emulator and the pad should survive the trip. Otherwise give
  // it back -- nobody is using it, and the lease would hold the heap for
  // nothing.
  if (!bleturner::status().connected && !running.load(std::memory_order_acquire)) {
    bleturner::releaseRadioForGamepad();
  }
  goTo(running.load(std::memory_order_acquire) ? Screen::Menu : Screen::Settings);
}

// --- the loop --------------------------------------------------------------

// Back: out of the app from the library, out of the game to the menu, and
// back up the menus otherwise. The first Back means stop playing, the second
// means leave -- Connect Four's rule, and the one docs/shelf.md expects. The
// Back key, the left-edge swipe and the header chevron all land here.
void GameBoyActivity::goBack() {
  switch (screen) {
    case Screen::Library:
      shelf::leave(renderer, mappedInput);
      return;
    case Screen::Playing:
      goTo(Screen::Menu);
      return;
    case Screen::Menu:
      goTo(Screen::Playing);
      return;
    case Screen::Settings:
      goTo(Screen::Menu);
      return;
    case Screen::Controllers:
      // Back walks the screen's inner views out first.
      if (learner.running()) {
        learner.cancel();
        controllersSignature = 0;
        requestUpdate();
        return;
      }
      if (controllersView == gbui::ControllerView::Scan) {
        bleturner::scan(0);
        controllersView = gbui::ControllerView::Menu;
        controllersSelected = -1;
        controllersSignature = 0;
        requestUpdate();
        return;
      }
      if (controllersView == gbui::ControllerView::Map) {
        controllersView = gbui::ControllerView::Menu;
        controllersSelected = -1;
        controllersSignature = 0;
        requestUpdate();
        return;
      }
      closeControllers();
      return;
    case Screen::TurboConfirm:
      // Back out of the warning is a CANCEL, not a dismissal: the player saw
      // it either way, and leaving the setting on would be the one outcome
      // nobody asked for.
      turbo.cancel();
      settings.refresh = 1;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
      (void)gb::save(settings, settingsAreColour);
#endif
      goTo(Screen::Settings);
      return;
    case Screen::ChooseSave:
      // Not a pick: nothing loaded, nothing written, back to the list.
      stopGame();
      goTo(Screen::Library);
      return;
  }
}

void GameBoyActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }

  if (screen == Screen::Playing) {
    if (!running.load(std::memory_order_acquire)) {
      // An error screen: any tap leaves it, since the emulator never started.
      int tx = 0;
      int ty = 0;
      if (mappedInput.wasScreenTapped(tx, ty)) {
        mappedInput.swallowCurrentTouch();
        goTo(Screen::Library);
      }
      return;
    }
    handleGameInput();
    // A pad that dropped mid-game comes back on its own, on a slow timer.
    const uint32_t nowMs = millis();
    if (nowMs >= nextPadRetryMs) {
      nextPadRetryMs = nowMs + kPadReconnectMs;
      const auto padSt = bleturner::status();
      if (settings.bluetoothEnabled && lastPadAddr[0] != '\0' && bleturner::gamepadLeaseHeld() && !padSt.connected &&
          !padSt.scanning && !padSt.connecting) {
        (void)bleturner::connectGamepad(lastPadAddr);
      }
    }
    if (menuRequested) {
      menuRequested = false;
      // The buttons move under the finger, so the contact that opened the menu
      // must not press whatever lands where it was.
      mappedInput.swallowCurrentTouch();
      activeTouch = TouchControl::None;
      touchJoypadMask = 0;
      applyJoypad();
      goTo(Screen::Menu);
      return;
    }
    const uint64_t nowUs = nowMicros();
    if (nowUs >= nextDisplayUs) {
      displayDue.store(true, std::memory_order_release);
      // Do not accumulate an unbounded display backlog when a refresh takes
      // longer than one period.
      nextDisplayUs = nowUs + kDisplayPeriodUs;
      requestUpdate();
    }
    // The emulator has its own task; leave CPU 1 to the render task between
    // input polls. This activity skips the main loop's own delay.
    delay(2);
    return;
  }

  // The library pages on the two side keys, the way docs/shelf.md's own folder
  // list does. Without this `libraryTopRow` never moved and every ROM past the
  // first page was unreachable -- the screen drew a page counter for a list
  // nothing could turn.
  if (screen == Screen::Library) {
    // FORK CHANGE (CrossRetro): a vertical swipe pages too, as BASIC's list
    // does (up for the next page, like pushing the page away). The X4 Pro's
    // side keys are easy to miss and the list had no other way past its first
    // page from the touch screen.
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    const bool forward =
        mappedInput.wasReleased(MappedInputManager::Button::Down) || swipe == MappedInputManager::SwipeDir::Up;
    const bool backward =
        mappedInput.wasReleased(MappedInputManager::Button::Up) || swipe == MappedInputManager::SwipeDir::Down;
    if (forward || backward) {
      const int rows = gb::rowCount(library);
      const int perPage = gbui::libraryRowsPerPage();
      if (rows > perPage) {
        const int next = libraryTopRow + (forward ? perPage : -perPage);
        // Clamped, not wrapped. docs/shelf.md: walking off the last page is the
        // one step nobody ever means, and a repaint that redraws the same rows
        // says a step was taken when none was.
        const int last = ((rows - 1) / perPage) * perPage;
        const int clamped = next < 0 ? 0 : (next > last ? last : next);
        if (clamped != libraryTopRow) {
          libraryTopRow = clamped;
          requestUpdate();
        }
      }
      return;
    }
  }

  // The chrome screens route taps through the interaction table.
  if (screen == Screen::Controllers) pumpControllers();
  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case gbui::ActionLibraryRow:
      openRow(event.value);
      return;

    case gbui::ActionSaveSlotRow: {
      if (screen != Screen::ChooseSave || !choosingSlot) return;
      const gb::SlotPlan plan =
          event.value == static_cast<int>(gb::SaveSlot::Auto) ? gb::SlotPlan::LoadAuto : gb::SlotPlan::LoadSave;
      // Failure shows its reason on the Playing screen, as openRow does.
      (void)finishStartGame(plan);
      goTo(Screen::Playing);
      return;
    }

    case gbui::ActionMenuRow:
      switch (static_cast<gbui::MenuRow>(event.value)) {
        case gbui::MenuRow::Resume:
          goTo(Screen::Playing);
          return;
        case gbui::MenuRow::Save:
          if (!batteryBacked) return;
          if (!saveCartRam(gb::SaveSlot::Save)) LOG_ERR(TAG, "Save from the menu failed");
          requestUpdate();
          return;
        case gbui::MenuRow::Settings:
          settingsSelected = -1;
          goTo(Screen::Settings);
          return;
        case gbui::MenuRow::Quit:
          // Quit SAVES first, which is what the row says it does.
          turbo.onQuit();
          applyTurboToDisplay();
          stopGame();
          scanLibrary();
          goTo(Screen::Library);
          return;
        case gbui::MenuRow::Count:
          return;
      }
      return;

    case gbui::ActionSettingRow: {
      switch (static_cast<gbui::SettingRow>(event.value)) {
        case gbui::SettingRow::Layout:
          settings.layout = settings.layout == 0 ? 1 : 0;
          applyLayoutFromSettings();
          break;
        case gbui::SettingRow::TouchControls:
          settings.touchControls = settings.touchControls != 0 ? 0 : 1;
          break;
        case gbui::SettingRow::ShowTitle:
          settings.showGameTitle = settings.showGameTitle != 0 ? 0 : 1;
          break;
        case gbui::SettingRow::SideKeys:
          settings.sideKeysSwapped = settings.sideKeysSwapped != 0 ? 0 : 1;
          break;
        case gbui::SettingRow::Controllers:
          goTo(Screen::Controllers);
          return;
        case gbui::SettingRow::Turbo: {
          const gb::Turbo::Request request = turbo.toggle();
          if (request == gb::Turbo::Request::Refused) return;  // unsupported panel
          if (request == gb::Turbo::Request::NeedsConfirmation) {
            goTo(Screen::TurboConfirm);
            return;
          }
          settings.refresh = turbo.enabled() ? 2 : 1;
          break;
        }
        case gbui::SettingRow::Count:
          return;
      }
      settingsSelected = event.value;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
      (void)gb::save(settings, settingsAreColour);
#endif
      requestUpdate();
      return;
    }

    case gbui::ActionTurboEnable:
      turbo.confirm();
      settings.refresh = turbo.enabled() ? 2 : 1;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
      (void)gb::save(settings, settingsAreColour);
#endif
      goTo(Screen::Settings);
      return;

    case gbui::ActionTurboCancel:
      // Cancel records that the warning was READ, so it is not shown again,
      // and leaves the setting off.
      turbo.cancel();
      settings.refresh = 1;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
      (void)gb::save(settings, settingsAreColour);
#endif
      goTo(Screen::Settings);
      return;

    case gbui::ActionBack:
      // The chevron in the band: the same route out as the Back key.
      goBack();
      return;

    case gbui::ActionBackToMenu:
      goTo(running.load(std::memory_order_acquire) ? Screen::Menu : Screen::Library);
      return;

    case gbui::ActionControllerRow:
      activateControllersRow(event.value);
      return;

    case gbui::ActionControllersDone:
      closeControllers();
      return;

    default:
      return;
  }
}

// --- drawing ---------------------------------------------------------------

void GameBoyActivity::drawGameFrame() {
  const uint8_t frameIndex = readyFrame.load(std::memory_order_acquire);
  if (frameIndex > 1) return;
  const uint8_t* source = frameBuffers[frameIndex];
  uint8_t* framebuffer = renderer.getFrameBuffer();
  if (source == nullptr || framebuffer == nullptr) return;

  // Claim the exact source buffer before reading it. The emulator task checks
  // this marker before starting its next frame, and the claim is held until the
  // refresh has consumed the panel framebuffer.
  renderFrame.store(frameIndex, std::memory_order_release);
  const bool drawn =
      portrait ? drawGameFramePortrait(source, framebuffer) : drawGameFrameLandscape(source, framebuffer);
  if (!drawn) renderFrame.store(0xFF, std::memory_order_release);
}

bool GameBoyActivity::drawGameFrameLandscape(const uint8_t* source, uint8_t* framebuffer) {
  // LandscapeCounterClockwise is the native X4 Pro framebuffer orientation, so
  // logical (x,y) maps straight to physical (x,y). A game line's panel rows
  // differ only by their y parity: two are built, the rest copied.
  const int panelBytes = renderer.getDisplayWidthBytes();
  const int screenW = renderer.getDisplayWidth();
  const int rowBytes = gameW / 8;
  if (panelBytes <= 0 || screenW <= 0 || gameX < 0 || gameX % 8 != 0 || gameX + gameW > screenW ||
      rowBytes > kMaxGameRowBytes) {
    return false;
  }
  if (useWalnutCgb) {
    return cgbdither::cgbDitherFrame(source, framebuffer, gameX, gameY, scale, panelBytes, renderer.getDisplayHeight(),
                                     false);
  }
  uint8_t patterns[2][4][2];
  gamePatterns(patterns, scale, /*alongIsX=*/true);
  uint8_t rows[2][kMaxGameRowBytes];
  for (int gy = 0; gy < kGameHeight; ++gy) {
    const uint8_t* line = source + gy * kGameWidth;
    for (int parity = 0; parity < 2; ++parity) {
      buildGameRow(rows[parity], line, 1, kGameWidth, scale, patterns[parity]);
    }
    for (int sy = 0; sy < scale; ++sy) {
      const int panelY = gy * scale + sy;
      uint8_t* out = framebuffer + static_cast<size_t>(gameY + panelY) * panelBytes + gameX / 8;
      std::memcpy(out, rows[panelY & 1], static_cast<size_t>(rowBytes));
    }
  }
  return true;
}

bool GameBoyActivity::drawGameFramePortrait(const uint8_t* source, uint8_t* framebuffer) {
  // Portrait turns the panel a quarter: logical (x, y) is panel
  // (y, panelHeight - 1 - x), so each game column is one panel row with the
  // game's lines running along it. A column's panel rows differ only by their x
  // parity: two are built, the rest copied.
  const int panelBytes = renderer.getDisplayWidthBytes();
  const int panelW = renderer.getDisplayWidth();
  const int panelH = renderer.getDisplayHeight();
  const int rowBytes = gameH / 8;
  if (panelBytes <= 0 || gameY % 8 != 0 || gameH % 8 != 0 || gameX < 0 || gameX + gameW > panelH ||
      gameY + gameH > panelW || rowBytes > kMaxGameRowBytes) {
    return false;
  }
  if (useWalnutCgb) {
    return cgbdither::cgbDitherFrame(source, framebuffer, gameX, gameY, scale, panelBytes, panelH, true);
  }
  uint8_t patterns[2][4][2];
  gamePatterns(patterns, scale, /*alongIsX=*/false);
  uint8_t rows[2][kMaxGameRowBytes];
  for (int gx = 0; gx < kGameWidth; ++gx) {
    for (int parity = 0; parity < 2; ++parity) {
      buildGameRow(rows[parity], source + gx, kGameWidth, kGameHeight, scale, patterns[parity]);
    }
    for (int sx = 0; sx < scale; ++sx) {
      const int dstX = gx * scale + sx;
      uint8_t* out = framebuffer + static_cast<size_t>(panelH - 1 - (gameX + dstX)) * panelBytes + gameY / 8;
      std::memcpy(out, rows[dstX & 1], static_cast<size_t>(rowBytes));
    }
  }
  return true;
}

void GameBoyActivity::drawControls() {
  const uint8_t currentMask = static_cast<uint8_t>(physicalJoypadMask | touchJoypadMask | gamepadJoypadMask);

  // The frame sits one pixel outside the game. In portrait at 3x the game is
  // 480 wide and fills the screen, so there is no room for the side edges:
  // drawing them put a column at x=480, past the panel, and logged one GFX
  // range error per row on every redraw. Draw only the edges that fit.
  const int screenW = renderer.getScreenWidth();
  if (gameX >= 1 && gameX + gameW < screenW) {
    renderer.drawRect(gameX - 1, gameY - 1, gameW + 2, gameH + 2, true);
  } else {
    renderer.drawLine(gameX, gameY - 1, gameX + gameW - 1, gameY - 1, true);
    renderer.drawLine(gameX, gameY + gameH, gameX + gameW - 1, gameY + gameH, true);
  }
  // 16, not 8. host-tests/fmtwidth reasons about the TYPE rather than the
  // range: "%u" of an unsigned can print ten digits, plus the escaped percent
  // and the terminator, so an 8-byte buffer is provably too small even though a
  // battery percentage never exceeds three characters. Ink-boy's copy of this
  // line used 8 and nothing in its tree checked.
  char battery[16];
  std::snprintf(battery, sizeof(battery), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
  const int batteryWidth = renderer.getTextWidth(UI_10_FONT_ID, battery);
  const int batteryX = std::max(0, renderer.getScreenWidth() - batteryWidth - 8);
  if (settings.showGameTitle != 0) {
    const char* name = gameTitle[0] != '\0' ? gameTitle : "GAME BOY";
    const int available = std::max(1, batteryX - titleX - 8);
    const std::string visible = renderer.truncatedText(UI_10_FONT_ID, name, available, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, titleX, titleY, visible.c_str(), true, EpdFontFamily::BOLD);
  }
  renderer.drawText(UI_10_FONT_ID, batteryX, titleY, battery, true, EpdFontFamily::REGULAR);

  if (settings.touchControls == 0) return;
  for (size_t i = 0; i < controlCount; ++i) {
    const ControlButton& c = controls[i];
    const uint8_t bit = joypadBitForTouch(c.control);
    const bool active = bit != 0 ? (currentMask & bit) != 0 : activeTouch == c.control;
    renderer.fillRect(c.x + 1, c.y + 1, c.w - 2, c.h - 2, active);
    renderer.drawRect(c.x, c.y, c.w, c.h, true);
    const int tw = renderer.getTextWidth(UI_10_FONT_ID, c.label);
    renderer.drawText(UI_10_FONT_ID, c.x + (c.w - tw) / 2, c.y + c.h / 2 - 7, c.label, !active, EpdFontFamily::BOLD);
  }
}

void GameBoyActivity::renderChrome() {
  namespace fui = freeink::ui;
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  switch (screen) {
    case Screen::Library: {
      gbui::LibraryModel model;
      model.library = &library;
      model.selected = librarySelected;
      model.topRow = libraryTopRow;
      model.empty = library.count == 0;
      gbui::buildLibrary(surface, model);
      break;
    }
    case Screen::Menu: {
      gbui::MenuModel model;
      model.title = gameTitle;
      model.canSave = batteryBacked;
      model.saved = savedRecently;
      gbui::buildMenu(surface, model);
      break;
    }
    case Screen::Settings: {
      gbui::SettingsModel model;
      model.settings = settings;
      model.selected = settingsSelected;
      model.sideKeysSwapped = settings.sideKeysSwapped != 0;
      model.turboEnabled = turbo.enabled();
      model.turboSupported = turbo.panelSupported();
      model.panelLabel = turbo.panelLabel();
      gbui::buildSettings(surface, model);
      break;
    }
    case Screen::TurboConfirm: {
      gbui::TurboConfirmModel model;
      model.panelLabel = turbo.panelLabel();
      gbui::buildTurboConfirm(surface, model);
      break;
    }
    case Screen::Controllers: {
      gbui::ControllersModel model;
      fillControllersModel(model);
      gbui::buildControllers(surface, model);
      break;
    }
    case Screen::ChooseSave: {
      char saveWhen[24];
      char autoWhen[24];
      formatSlotTime(gb::SaveSlot::Save, saveWhen, sizeof(saveWhen));
      formatSlotTime(gb::SaveSlot::Auto, autoWhen, sizeof(autoWhen));
      gbui::SaveChoiceModel model;
      model.title = gameTitle;
      model.saveWhen = saveWhen;
      model.autoWhen = autoWhen;
      model.autoIsNewer = gb::newerSlot(slotRecord) == gb::SaveSlot::Auto;
      gbui::buildSaveChoice(surface, model);
      break;
    }
    case Screen::Playing:
      break;
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "GameBoy");
  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}

void GameBoyActivity::render(RenderLock&&) {
  if (screen != Screen::Playing) {
    // The orientation belongs to the game; the chrome is always portrait.
    renderer.setOrientation(GfxRenderer::Portrait);
    renderChrome();
    return;
  }

  // Returning from chrome must put the game back in its own orientation, not
  // leave the renderer in the Portrait it used for the menu.
  renderer.setOrientation(portrait ? GfxRenderer::Portrait : GfxRenderer::LandscapeCounterClockwise);

  // Taken at the START: a request made while this refresh runs then starts the
  // next one straight away. Cleared at the end it was lost, and the screen
  // waited up to a display period for the next request.
  if (!displayDue.exchange(false, std::memory_order_acq_rel)) return;

  if (!running.load(std::memory_order_acquire)) {
    renderer.clearScreen(0xFF);
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2 - 32, "GAME BOY", true,
                              EpdFontFamily::BOLD);
    if (error[0] != '\0') {
      renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2 + 8, error, true);
    }
    renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2 + 70, "Touch the screen to go back", true);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  const bool cleaning = fullRefreshDue.exchange(false, std::memory_order_acq_rel);
  // The panel is single-buffered, so the framebuffer keeps the title and the
  // buttons from the last picture: they are redrawn only when they change, and
  // on every cleaning refresh in case something else drew on the screen.
  const uint8_t mask = static_cast<uint8_t>(physicalJoypadMask | touchJoypadMask | gamepadJoypadMask);
  static uint32_t lastChrome = 0xFFFFFFFFu;
  const uint32_t chrome = static_cast<uint32_t>(mask) | (static_cast<uint32_t>(activeTouch) << 8) |
                          (portrait ? 0x10000u : 0u) | (settings.touchControls != 0 ? 0x20000u : 0u) |
                          (settings.showGameTitle != 0 ? 0x40000u : 0u) |
                          (static_cast<uint32_t>(powerManager.getBatteryPercentage() & 0x7FU) << 20);
  const bool redrawChrome = cleaning || chrome != lastChrome;
  if (redrawChrome) renderer.clearScreen(0xFF);
  drawGameFrame();
  // The picture is in the panel framebuffer now: hand the Game Boy frame back
  // BEFORE the refresh, which takes hundreds of milliseconds. Otherwise the
  // emulator, with both buffers held, would stand still for the whole refresh.
  releaseRenderedFrame();
  if (redrawChrome) {
    drawControls();
    lastChrome = chrome;
  }
  // A cleaning refresh clears the ghosting a quarter-second differential
  // refresh accumulates. PLAN.md keeps this even with the fast paths gone.
  renderer.displayBuffer(cleaning ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}

// --- the cores' callbacks --------------------------------------------------

uint8_t GameBoyActivity::romRead(gb_s* state, const uint_fast32_t addr) {
  auto* self = state != nullptr ? static_cast<GameBoyActivity*>(state->direct.priv) : nullptr;
  if (self == nullptr || self->rom == nullptr || addr >= self->romSize) return 0xFF;
  return self->rom[addr];
}

uint8_t GameBoyActivity::cartRamRead(gb_s* state, const uint_fast32_t addr) {
  auto* self = state != nullptr ? static_cast<GameBoyActivity*>(state->direct.priv) : nullptr;
  if (self == nullptr || self->cartRam == nullptr || addr >= self->cartRamSize) return 0xFF;
  return self->cartRam[addr];
}

void GameBoyActivity::cartRamWrite(gb_s* state, const uint_fast32_t addr, const uint8_t value) {
  auto* self = state != nullptr ? static_cast<GameBoyActivity*>(state->direct.priv) : nullptr;
  if (self == nullptr || self->cartRam == nullptr || addr >= self->cartRamSize) return;
  // Only a CHANGE marks the save dirty, so a game that rewrites the same byte
  // every frame does not force a write every autosave period.
  if (self->cartRam[addr] != value) {
    for (bool& dirty : self->slotDirty) dirty = true;
  }
  self->cartRam[addr] = value;
}

void GameBoyActivity::lcdDrawLine(gb_s* state, const uint8_t* pixels, const uint_fast8_t line) {
  auto* self = state != nullptr ? static_cast<GameBoyActivity*>(state->direct.priv) : nullptr;
  if (self != nullptr) self->writeGameBoyLine(pixels, line);
}

void GameBoyActivity::walnutLcdDrawLine(void* user, const uint8_t* pixels, const uint_fast8_t line) {
  auto* self = static_cast<GameBoyActivity*>(user);
  if (self != nullptr) self->writeGameBoyLine(pixels, line);
}

void GameBoyActivity::walnutFatalError(void* user, const int errorCode, const uint16_t address) {
  auto* self = static_cast<GameBoyActivity*>(user);
  if (self == nullptr) return;
  LOG_ERR(TAG, "Game Boy Color fatal error=%d addr=0x%04X", errorCode, address);
  // AUTO-SAVE, never SAVE: the RAM of a crashed game may be wrong.
  if (!self->saveCartRam(gb::SaveSlot::Auto)) LOG_ERR(TAG, "Emergency save failed");
  // NOT a restart. Ink-boy reboots the device here; this fork shows the error
  // screen and lets the player go back to the library, because a reader that
  // reboots itself over a bad cartridge loses whatever the rest of the device
  // was doing. The callback must not return (the core's error path ends in
  // "unreachable"), so the task parks here for good.
  self->fatal.store(true, std::memory_order_release);
  self->showError("The game stopped unexpectedly");
  self->parkAfterFatal();
}

void GameBoyActivity::writeGameBoyLine(const uint8_t* pixels, const uint_fast8_t line) {
  if (pixels == nullptr || line >= kGameHeight || frameBuffers[writeFrame] == nullptr) return;
  std::memcpy(frameBuffers[writeFrame] + static_cast<size_t>(line) * kGameWidth, pixels, kGameWidth);
}

void GameBoyActivity::fatalError(gb_s* state, const enum gb_error_e errorCode, const uint16_t addr) {
  auto* self = state != nullptr ? static_cast<GameBoyActivity*>(state->direct.priv) : nullptr;
  if (self == nullptr) return;
  LOG_ERR(TAG, "Game Boy fatal error=%d addr=0x%04X", static_cast<int>(errorCode), addr);
  // AUTO-SAVE, never SAVE: the RAM of a crashed game may be wrong.
  if (!self->saveCartRam(gb::SaveSlot::Auto)) LOG_ERR(TAG, "Emergency save failed: %s", self->autoSavePath);
  // Never return: Peanut-GB ends every error site in __builtin_unreachable().
  self->fatal.store(true, std::memory_order_release);
  self->showError("The game stopped unexpectedly");
  self->parkAfterFatal();
}

const char* GameBoyActivity::initErrorString(const int errorCode) {
  switch (static_cast<gb_init_error_e>(errorCode)) {
    case GB_INIT_CARTRIDGE_UNSUPPORTED:
      return "Unsupported cartridge";
    case GB_INIT_INVALID_CHECKSUM:
      return "Invalid ROM checksum";
    case GB_INIT_NO_ERROR:
      return "";
    default:
      return "Unknown Game Boy ROM error";
  }
}
