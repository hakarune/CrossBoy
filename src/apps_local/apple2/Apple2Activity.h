#pragma once

// The Apple II app: an Apple II+ with 64KB and a Disk II, playing .dsk, .do,
// .po, .d13 and .nib images from /Games/Apple2 on the card. Written for CrossRetro
// (GPL-3.0-or-later).
//
// The player supplies the ROMs (see Apple2Library.h): Apple's are copyrighted,
// so nothing of theirs is in this firmware. With only the main ROM, the
// APPLESOFT BASIC row still works; disks also need the Disk II boot ROM.
//
// The shape follows the Game Boy app: one activity with a screen enum, the
// emulator on its own task on CPU 0 so the panel's SPI streaming on CPU 1 is
// not slowed, and the picture drawn straight onto the panel. What differs is
// pacing. An Apple II program mostly waits for a key, so the screen is only
// refreshed when video memory actually changed, and the machine runs at its
// own 1.02 MHz except while the disk motor turns, when it runs flat out: a
// disk that loads in ten seconds on the real thing loads in one or two here.
//
// Input is the touch keyboard under the picture, plus the two side keys:
// the left one is SPACE and the right one is RETURN, the two keys turn-based
// games ask for most. The left-edge back swipe opens the menu, as does MENU.
//
// Leaving, quitting or sleeping saves the whole machine beside the disk
// (OREGON.dsk gets OREGON.a2s) and writes anything the program wrote to the
// disk back into the image, so a game picks up where it was.

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "Apple2Keyboard.h"
#include "Apple2Library.h"
#include "Apple2Machine.h"
#include "Apple2Screens.h"

class Apple2Activity final : public Activity {
 public:
  Apple2Activity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Apple2", renderer, mappedInput) {}
  ~Apple2Activity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  void prepareForSleep() override;

  // The machine paces itself on its own task; the main loop's delay would only
  // add input latency while playing.
  bool skipLoopDelay() override { return screen == Screen::Playing; }

 private:
  enum class Screen : uint8_t { Library, Playing, Menu, Swap };

  // --- the card ---------------------------------------------------------------
  void scanLibrary();
  bool readWholeFile(const char* path, uint8_t* out, size_t capacity, size_t& size);

  // --- a session ----------------------------------------------------------------
  // `disk` is an index into the library, or -1 for no disk (BASIC).
  bool start(int disk);
  bool insertDisk(int disk);
  // Puts the boot PROM the inserted disk needs at $C600; false (with `error`
  // set) when the card has no dump of that one.
  bool pickDiskRom();
  // Stops the machine; with `save`, writes the disk back and the state out.
  void stop(bool save);
  // Leaves the running machine for the disk list. With `keep` it is saved to
  // resume; without, its saved state is deleted so the disk boots afresh.
  // Either way the disk itself is written back.
  void leaveGame(bool keep);
  void flushDisk();
  bool saveState();
  void freeSession();
  void showError(const char* text);

  // --- the emulator task ------------------------------------------------------
  void startEmuTask();
  void stopEmuTask();
  static void emuTaskEntry(void* arg);
  void emuTaskLoop();

  // --- screens --------------------------------------------------------------------
  void goTo(Screen next);
  void goBack();
  void openRow(int row);
  void handleMenuRow(a2ui::MenuRow row);
  void handlePlayingInput();
  void fillLibraryModel(a2ui::LibraryModel& model) const;
  void stepLibraryPage(int step);
  void renderChrome();
  void renderPlaying();
  void drawPicture(const uint8_t* frame);
  void drawStatus();
  void drawKeyboard();

  Screen screen = Screen::Library;
  int libraryTopRow = 0;
  apple2::library::Library* library = nullptr;  // in PSRAM, made on the first scan
  bool basicHasState = false;
  char romPath[apple2::library::kMaxPath] = {};
  char diskRomPath[apple2::library::kMaxPath] = {};
  char diskRom13Path[apple2::library::kMaxPath] = {};
  char error[160] = {};

  // The session: all of it in PSRAM, all of it freed on the way out.
  apple2::Machine* machine = nullptr;
  uint8_t* nib = nullptr;
  uint8_t* image = nullptr;
  size_t imageSize = 0;
  int currentDisk = -1;
  char diskPath[apple2::library::kMaxPath] = {};
  char statePath[apple2::library::kMaxPath] = {};
  char title[apple2::library::kMaxName + 1] = {};

  // The picture last sent to the panel, and the one being composed. A refresh
  // happens only when they differ (or the keyboard's state changed).
  uint8_t* frameNext = nullptr;
  uint8_t* frameShown = nullptr;
  bool frameValid = false;
  uint32_t chromeShown = 0xFFFFFFFFu;
  uint32_t refreshes = 0;

  apple2::kbd::Key keys[apple2::kbd::kMaxKeys] = {};
  int keyCount = 0;
  bool symbols = false;
  bool ctrl = false;

  unsigned long lastVideoCheckMs = 0;
  unsigned long lastFlushMs = 0;

  TaskHandle_t emuTask = nullptr;
  SemaphoreHandle_t machineLock = nullptr;
  std::atomic<bool> emuRun{false};
  std::atomic<bool> emuStopped{true};
  std::atomic<bool> emuPaused{false};

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
