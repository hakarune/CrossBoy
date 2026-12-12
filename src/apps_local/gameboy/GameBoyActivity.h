#pragma once

// The Game Boy app. Ported from Ink-boy's GameBoyActivity (MIT, thebitsworld),
// which is itself where the two emulator cores came into this tree from.
//
// ONE activity with a screen enum, not Ink-boy's two. Ink-boy launches the
// emulator from CrossInk's file browser, so its library and its emulator are
// separate activities; this fork has no parameterised activity push, and every
// multi-screen app here (study, wikipedia, xkcd, instapaper) is one activity
// with a screen member. Folding the library in costs nothing, needs no
// ActivityManager edit -- which LOCAL_SCOPE.md asks apps to avoid -- and makes
// the library list a host-testable screen builder.
//
// What was dropped from Ink-boy's version, each for a reason PLAN.md gives:
//
//   * EVERY fast-refresh path. `setFastRefreshTuning`, `setFastRefreshDuScale`,
//     `setFastRefreshDiffWindow`, `setDisplaySpiHz`, `lastRefreshTimings`,
//     `displayBufferOverlapped` and `kRefreshPresets[1]` are all gone, and none
//     of them exists in this fork's SDK yet. Item 6 adds them to the SDK and
//     puts them back behind the Turbo toggle. The STRUCTURE is kept so that is
//     a small change: the periodic cleaning refresh still runs, the settings
//     still carry a `refresh` field, and `fullRefreshDue` still exists.
//   * The ~250 lines of performance instrumentation, which measured those
//     paths through `lastRefreshTimings` and logged against `AppVersion` --
//     neither of which this fork has. PLAN.md item 6 task 5 is where a refresh
//     meter belongs, gated on the API that adds it.
//   * The BLE HID gamepad. That is item 5, in the SDK fork.
//   * `TouchRegistry`, which is CrossInk's own touch-target registry and does
//     not exist here. The activity hit-tests its own `controls` array, which is
//     what it already did; the registry was a second publication of the same
//     rects.
//   * `inputPollDelayMs()` and `blocksGlobalInput()`, which are CrossInk
//     Activity hooks this fork's Activity does not have.
//
// Multi-touch is NOT here either, and that is a scope decision worth knowing:
// PLAN.md task 6 asks for a touch D-pad with the side keys mapped to A/B, which
// is what this does. Ink-boy additionally reads two contacts so B+A can be held
// together, and this fork's SDK can do it -- `InputManager::getTouchSnapshot()`
// and `supportsMultiTouch()` are already there -- but the snapshot reports RAW
// controller coordinates and the normaliser that turns them into the 0..1 frame
// every other touch accessor uses is PRIVATE and keyed to BoardConfig's
// per-board calibration. Surfacing it means an SDK addition plus a HalGPIO seam
// plus a MappedInputManager seam, which is beyond this item. See PROGRESS.md.

#include <BlePageTurner.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "ControllerMap.h"
#include "ControllerStore.h"
#include "GameBoyLibrary.h"
#include "GameBoyRom.h"
#include "GameBoySaveSlots.h"
#include "GameBoyScreens.h"
#include "GameBoySettings.h"
#include "GameBoyTurbo.h"
#include "core/walnut_cgb_port.h"

extern "C" {
// The same configuration as core/peanut_gb_impl.c, so both see one gb_s layout.
#define PEANUT_GB_IS_LITTLE_ENDIAN 1
#define ENABLE_SOUND 0
#define ENABLE_LCD 1
#define PEANUT_GB_HEADER_ONLY
#include <peanut_gb.h>
#undef PEANUT_GB_HEADER_ONLY
}

class GameBoyActivity final : public Activity {
 public:
  GameBoyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("GameBoy", renderer, mappedInput) {}
  ~GameBoyActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  // The emulator paces itself; the main loop's own delay would add to that.
  bool skipLoopDelay() override { return true; }
  // A game being played is not an idle device. Only while actually playing: on
  // the library and the menu the reader should sleep as usual.
  bool preventAutoSleep() override { return screen == Screen::Playing; }
  // Save before the device sleeps. PLAN.md asks for an autosave on exit, sleep
  // and low battery, and this is the sleep one: prepareForSleep() runs before
  // the activity is replaced.
  void prepareForSleep() override;

 private:
  enum class Screen : uint8_t {
    // The front door: the ROM list. Back from here leaves the app.
    Library,
    Playing,
    // The in-game menu, which is where Resume/Save/Settings/Quit live.
    Menu,
    Settings,
    // BLE gamepads: scan, pair, forget and teach. PLAN.md item 5 task 5.
    Controllers,
    // The confirm dialog turbo raises the first time it is turned on.
    TurboConfirm,
    // "Continue from": SAVE or AUTO-SAVE, when a game has both and they
    // differ. The cores are loaded but not running until one is picked.
    ChooseSave,
  };

  enum class TouchControl : uint8_t {
    None,
    Up,
    Down,
    Left,
    Right,
    A,
    B,
    Select,
    Start,
    Menu,
  };

  struct ControlButton {
    TouchControl control;
    int x, y, w, h;
    const char* label;
  };

  static constexpr int kGameWidth = 160;
  static constexpr int kGameHeight = 144;
  // PLAN.md: 160x144 at integer 3x scale, which is 480x432 and exactly the
  // panel's width in portrait.
  static constexpr int kMaxScale = 3;
  static constexpr uint64_t kFramePeriodUs = 16743ULL;  // the Game Boy's ~59.73 Hz
  // Four pictures a second on the stock refresh, which is what the panel can
  // actually do (~680 ms a refresh on the X4 Pro's UC8279, so this is a ceiling
  // rather than a rate). Item 6's Turbo is what makes it faster.
  static constexpr uint64_t kDisplayPeriodUs = 250000ULL;
  static constexpr uint8_t kMaxCatchUpFrames = 4;
  static constexpr size_t kFrameBytes = kGameWidth * kGameHeight;
  static constexpr size_t kMaxControls = 10;
  // Battery-backed cartridge RAM is written out this often while it changes,
  // not only on exit, so a flat battery or a crash loses at most this much.
  static constexpr uint64_t kAutosavePeriodUs = 60000000ULL;
  // The cleaning refresh, KEPT from Ink-boy: PLAN.md says the periodic cleaning
  // refresh stays even though the fast-refresh paths go.
  static constexpr uint64_t kCleanPeriodUs = 60000000ULL;

  // --- the library ---------------------------------------------------------
  void scanLibrary();
  void openRow(int row);
  bool rememberLastPlayed();
  bool loadLastPlayed(char* out, size_t outSize);

  // --- the game ------------------------------------------------------------
  // Loads the ROM and cores and decides which save slot to start from. False
  // is an error already shown; true with `choosingSlot` set means the player
  // has to pick a slot first (Screen::ChooseSave), and finishStartGame() runs
  // once they do.
  bool startGame(const char* filename);
  // Reads the chosen slot (or none: a new game) and starts the emulator.
  bool finishStartGame(gameboy::SlotPlan plan);
  bool loadRom();
  bool initEmulator();
  // The file that holds `slot`, after recovering an interrupted write into
  // place, or nullptr when the slot is empty. GameBoySaveSlots.h has the slots.
  const char* resolveSlot(gameboy::SaveSlot slot);
  bool slotFilesMatch(const char* a, const char* b);
  bool readSlot(const char* path);
  void loadSlotRecord();
  void formatSlotTime(gameboy::SaveSlot slot, char* out, size_t outSize) const;
  bool saveCartRam(gameboy::SaveSlot slot);
  // saveCartRam() with the save mutex held: the temp-write-and-rename sequence
  // is only safe when one task runs it at a time.
  bool writeSaveCartRam(gameboy::SaveSlot slot);
  void stopGame();
  void cleanup();
  void showError(const char* message);

  // --- BLE gamepad (PLAN.md item 5) -----------------------------------------
  // Takes the radio for a gamepad and connects the remembered pad, when the
  // preference allows and one is known. Called when a game starts.
  void connectRememberedPad();
  // Everything the Controllers screen does between repaints: service the
  // learner, retry a dropped pad, refresh the status line.
  void pumpControllers();
  void activateControllersRow(int index);
  void closeControllers();
  // What Back does on the current screen; the key, the swipe and the header
  // chevron all call it.
  void goBack();
  // The current screen state, for buildControllers().
  void fillControllersModel(gbui::ControllersModel& model);
  // One gamepad report merged into the joypad. LEVEL state: the newest frame
  // wins, and an unread frame is superseded.
  void handleGamepadReport();

  void setLayout();
  void addControl(TouchControl control, int x, int y, int w, int h, const char* label);
  void applyLayoutFromSettings();

  void handleGameInput();
  void updateTouch(int x, int y);
  TouchControl hitTestTouch(int x, int y) const;
  static uint8_t joypadBitForTouch(TouchControl control);
  uint8_t joypadBitForButton(MappedInputManager::Button button) const;
  void applyJoypad();

  void runEmulation(uint64_t nowUs);
  void releaseRenderedFrame();
  void publishCompletedFrame();
  void drawGameFrame();
  bool drawGameFrameLandscape(const uint8_t* source, uint8_t* framebuffer);
  bool drawGameFramePortrait(const uint8_t* source, uint8_t* framebuffer);
  void drawControls();

  void startEmuTask();
  void stopEmuTask();
  static void emuTaskEntry(void* arg);
  void emuTaskLoop();
  // The cores' error paths sit in front of compiler "unreachable" markers
  // (Peanut-GB's PGB_UNREACHABLE, Walnut-CGB's own), so the fatal callbacks
  // must never return. This parks the emulator task, inert, until
  // stopEmuTask() ends it; it does not return.
  [[noreturn]] void parkAfterFatal();

  void goTo(Screen next);
  void renderChrome();

  // The emulator's callbacks. Static, because the cores take C function
  // pointers and reach `this` through their private pointer.
  static uint8_t romRead(gb_s* gb, uint_fast32_t addr);
  static uint8_t cartRamRead(gb_s* gb, uint_fast32_t addr);
  static void cartRamWrite(gb_s* gb, uint_fast32_t addr, uint8_t value);
  static void lcdDrawLine(gb_s* gb, const uint8_t* pixels, uint_fast8_t line);
  static void fatalError(gb_s* gb, enum gb_error_e error, uint16_t addr);
  static void walnutLcdDrawLine(void* user, const uint8_t* pixels, uint_fast8_t line);
  static void walnutFatalError(void* user, int errorCode, uint16_t address);
  void writeGameBoyLine(const uint8_t* pixels, uint_fast8_t line);
  static const char* initErrorString(int error);

  Screen screen = Screen::Library;
  gameboy::Library library;
  int librarySelected = -1;
  int libraryTopRow = 0;

  gameboy::Settings settings;
  // Which colour profile `settings` was loaded for, so a change is saved back
  // to the file it came from.
  bool settingsAreColour = false;
  int settingsSelected = -1;
  bool savedRecently = false;

  // Turbo. The state machine owns every rule; this class only tells it which
  // screen is live and hands `driving()` to the display. PLAN.md item 6's SDK
  // calls do not exist in this fork yet, so `applyTurboToDisplay()` is the one
  // place they go and today it only logs -- which keeps the state machine, the
  // dialog and the gate all testable and real before the driver lands.
  gameboy::Turbo turbo;
  // Ink-boy's measured preset for the validated panel: the stock X3 UC8279 DU
  // bank at 40% of its frame counts, the PLL at 0x0F, and the display SPI at
  // the controller's 20MHz rating rather than the driver's 10MHz. Named here
  // rather than spelled at the call site because they are the numbers
  // CHECKPOINT 4 is measuring.
  static constexpr uint8_t kTurboPll = 0x0F;
  static constexpr uint8_t kTurboDuPercent = 40;
  static constexpr uint32_t kTurboSpiHz = 20000000;
  void readPanelForTurbo();
  // `lockHeld` says the caller already owns the RenderLock.
  //
  // It is a parameter rather than something this function works out, because
  // getting it wrong HANGS THE DEVICE and nothing can detect it from inside:
  // `activityManager.renderingMutex` is `xSemaphoreCreateMutex()`, which is NOT
  // recursive, and both `onExit()` and `prepareForSleep()` are called with it
  // already held (ActivityManager.cpp:373 and :613). Taking it again there
  // deadlocks on the way out of the app. `RenderLock::peek()` cannot be used to
  // decide: it says the mutex is busy, not that THIS task is the owner.
  void applyTurboToDisplay(bool lockHeld = false);

  std::string romPath;
  // SAVE's three files. AUTO-SAVE's are below; slotFile() picks by slot.
  char savePath[gameboy::kMaxPathLength] = {};
  char tempSavePath[gameboy::kMaxPathLength] = {};
  char backupSavePath[gameboy::kMaxPathLength] = {};
  char autoSavePath[gameboy::kMaxPathLength] = {};
  char autoTempSavePath[gameboy::kMaxPathLength] = {};
  char autoBackupSavePath[gameboy::kMaxPathLength] = {};
  char slotRecordPath[gameboy::kMaxPathLength] = {};
  enum class SlotFile : uint8_t { Main, Temp, Backup };
  const char* slotFile(gameboy::SaveSlot slot, SlotFile which) const;
  // Which slot is newer, read at start and stamped after every slot write.
  gameboy::SlotRecord slotRecord;
  // Set while Screen::ChooseSave waits for a pick.
  bool choosingSlot = false;
  // Where each slot's bytes are, as resolveSlot() found them; nullptr = empty.
  // They point into the path members above.
  const char* slotSource[gameboy::kSaveSlotCount] = {};
  char playingName[gameboy::kMaxRomName + 1] = {};

  gb_s* gb = nullptr;
  WalnutCgbContext* cgb = nullptr;
  bool useWalnutCgb = false;
  uint8_t* rom = nullptr;
  size_t romSize = 0;
  uint8_t* cartRam = nullptr;
  size_t cartRamSize = 0;
  bool batteryBacked = false;

  // Two frames: the emulator writes one while the render task consumes the
  // other. `readyFrame` is the newest completed frame not yet consumed (0xFF =
  // none) and `renderFrame` is the one being copied into the panel buffer, so
  // the emulator can never overwrite either while the render task holds it.
  uint8_t* frameBuffers[2] = {nullptr, nullptr};
  uint8_t writeFrame = 0;
  std::atomic<uint8_t> readyFrame{0xFF};
  std::atomic<uint8_t> renderFrame{0xFF};

  uint8_t physicalJoypadMask = 0;
  uint8_t touchJoypadMask = 0;
  // The gamepad's contribution to the merge, from its newest report.
  uint8_t gamepadJoypadMask = 0;
  TouchControl activeTouch = TouchControl::None;

  // --- BLE gamepad state -----------------------------------------------------
  // The Controllers screen's inner view, and the list selection in it.
  gbui::ControllerView controllersView = gbui::ControllerView::Menu;
  int controllersSelected = -1;
  // The pad this session plays with: set when one is paired or found in the
  // store, and reconnected whenever the game starts.
  char lastPadAddr[gameboy::kAddrBytes] = {};
  char lastPadName[gameboy::kNameBytes] = {};
  // The scan list's storage: bleturner::found() points into the stack's own
  // buffers, which the next poll invalidates, so the rows are copied out.
  static constexpr uint8_t kMaxFoundPads = 8;
  char foundAddrs[kMaxFoundPads][gameboy::kAddrBytes] = {};
  char foundNames[kMaxFoundPads][gameboy::kNameBytes] = {};
  const char* foundRowLabels[kMaxFoundPads] = {};
  // The learner, driven one report at a time from pumpControllers().
  gameboy::MapLearner learner;
  gameboy::ControllerStore controllerStore;
  // The status line on the Controllers screen, and the repaint signature.
  char controllersStatus[48] = {};
  uint32_t controllersSignature = 0;
  uint32_t lastControllersPollMs = 0;
  // A dropped pad is retried this often while a game runs.
  static constexpr uint32_t kPadReconnectMs = 5000;
  static constexpr uint32_t kScanMs = 15000;
  // Axes are centred to +-511 (HidGamepad.h); 128 is the 25% deadzone the
  // gamepad host tests reason about.
  static constexpr int16_t kPadDeadzone = 128;
  uint32_t nextPadRetryMs = 0;

  int scale = kMaxScale;
  int gameX = 0;
  int gameY = 24;
  int gameW = kGameWidth * kMaxScale;
  int gameH = kGameHeight * kMaxScale;
  bool portrait = true;
  ControlButton controls[kMaxControls] = {};
  size_t controlCount = 0;
  int titleX = 0;
  int titleY = 0;

  std::atomic<bool> running{false};
  // The emulator task keeps running while chrome screens are up, but it must
  // not advance the game behind them: a menu that keeps playing is a menu whose
  // held buttons and elapsed time belong to a screen nobody is watching.
  std::atomic<bool> emuPaused{false};
  // A core raised its fatal error. Set before showError on the emulator task,
  // so the error screen skips the RenderLock-taking turbo restore (the exit
  // paths own that on the main task) and the callbacks know to park.
  std::atomic<bool> fatal{false};
  std::atomic<bool> displayDue{true};
  std::atomic<bool> fullRefreshDue{false};
  // Per slot: cartridge RAM changed since that slot was last written. The core
  // callback sets both; each slot's write clears its own. Indexed by
  // gameboy::slotIndex.
  bool slotDirty[gameboy::kSaveSlotCount] = {};
  bool menuRequested = false;

  uint64_t nextFrameUs = 0;
  uint64_t nextDisplayUs = 0;
  uint64_t nextAutosaveUs = 0;
  uint64_t nextCleanUs = 0;

  // The emulator runs on its own task on CPU 0: sharing CPU 1 with the render
  // task slowed the e-ink SPI streaming roughly threefold in Ink-boy's
  // measurements. It owns the emulator state and the autosave; the main loop
  // keeps input, the layout and display scheduling.
  TaskHandle_t emuTask = nullptr;
  std::atomic<bool> emuRun{false};
  std::atomic<bool> emuStopped{true};

  // Serializes saveCartRam() between the emulator task (autosave, and the
  // fatal-error emergency save) and the main task (menu Save, stopGame,
  // sleep). Without it, an autosave and a menu Save can interleave the
  // write-temp / stage-old / promote sequence and corrupt the save. Created in
  // onEnter, deleted in onExit -- never in cleanup(), which runs mid-session.
  SemaphoreHandle_t saveMutex = nullptr;

  char gameTitle[32] = {};
  char error[160] = {};

  // The chrome screens keep their own paint flag: the emulator screen repaints
  // on its own schedule and the others only when something changed.
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
