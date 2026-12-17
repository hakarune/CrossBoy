#include "Apple2Activity.h"

#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <utility>

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <esp_timer.h>
#endif

#include "../AppMemory.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxPageBar.h"
#include "../ui/ToyboxTheme.h"
#include "Apple2Video.h"
#include "fontIds.h"

namespace lib = apple2::library;
namespace kbd = apple2::kbd;
namespace lay = apple2::layout;
using apple2::DiskII;
using apple2::Machine;

namespace {

constexpr char TAG[] = "APPLE2";
constexpr char kBasicState[] = "/Games/Apple2/BASIC.a2s";
// How often the picture is compared for changes while playing. The panel takes
// most of a second to refresh, so checking faster would only queue renders.
constexpr unsigned long kVideoCheckMs = 120;
// Disk writes reach the card this often while playing, not only on exit, so a
// flat battery loses at most this much of a game's save.
constexpr unsigned long kFlushEveryMs = 30000;
// Every so many refreshes, a cleaning one clears the ghosting fast refreshes
// leave behind.
constexpr uint32_t kCleanEvery = 30;
// While the disk motor turns, the machine runs flat out in slices this long.
constexpr uint64_t kFastSliceUs = 12000;

uint64_t nowMicros() {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  return static_cast<uint64_t>(esp_timer_get_time());
#else
  return static_cast<uint64_t>(micros());
#endif
}

}  // namespace

std::unique_ptr<Activity> Apple2Activity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<Apple2Activity>(renderer, mappedInput);
}

Apple2Activity::~Apple2Activity() {
  stopEmuTask();
  freeSession();
  if (machineLock != nullptr) {
    vSemaphoreDelete(machineLock);
    machineLock = nullptr;
  }
  if (library != nullptr) {
    library->~Library();
    appmem::release(library);
    library = nullptr;
  }
}

void Apple2Activity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  renderer.setOrientation(GfxRenderer::Portrait);
  if (machineLock == nullptr) machineLock = xSemaphoreCreateMutex();
  error[0] = '\0';
  libraryTopRow = 0;
  screen = Screen::Library;
  scanLibrary();
  requestUpdate();
}

void Apple2Activity::onExit() {
  // Called with the RenderLock held; nothing here takes it.
  stop(/*save=*/true);
  Activity::onExit();
}

void Apple2Activity::prepareForSleep() {
  // Sleep counts as leaving: the disk and the machine are saved, and the next
  // visit resumes from them.
  stop(/*save=*/true);
}

// --- the card ----------------------------------------------------------------

void Apple2Activity::scanLibrary() {
  romPath[0] = '\0';
  diskRomPath[0] = '\0';
  diskRom13Path[0] = '\0';
  basicHasState = false;
  if (library == nullptr) {
    void* mem = appmem::alloc(sizeof(lib::Library));
    if (mem == nullptr) {
      LOG_ERR(TAG, "OOM: library");
      return;
    }
    library = new (mem) lib::Library();
  }
  library->count = 0;
  library->folderCount = 0;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Created if missing, so the folder is there to put things in from the web
  // portal's file manager before anything has been added.
  Storage.mkdir(lib::kDir);
  auto name = makeUniqueNoThrow<char[]>(lib::kMaxName + 16);
  auto full = makeUniqueNoThrow<char[]>(lib::kMaxPath);
  auto state = makeUniqueNoThrow<char[]>(lib::kMaxPath);
  auto prom = makeUniqueNoThrow<uint8_t[]>(apple2::Machine::kDiskRomBytes);
  if (!name || !full || !state || !prom) {
    LOG_ERR(TAG, "OOM: scan buffers");
    return;
  }
  // kDir first, then each folder found in it (one level, no deeper). Disks
  // and ROMs count wherever they sit.
  for (int folder = -1; folder < library->folderCount; ++folder) {
    char dirPath[lib::kMaxPath];
    if (folder < 0) {
      std::snprintf(dirPath, sizeof(dirPath), "%s", lib::kDir);
    } else if (std::snprintf(dirPath, sizeof(dirPath), "%s/%s", lib::kDir, library->folders[folder]) >=
               static_cast<int>(sizeof(dirPath))) {
      continue;
    }
    auto dir = Storage.open(dirPath);
    if (!dir || !dir.isDirectory()) continue;
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      entry.getName(name.get(), lib::kMaxName + 16);
      if (name[0] == '.') continue;
      if (entry.isDirectory()) {
        if (folder < 0) (void)lib::addFolder(*library, name.get());
        continue;
      }
      if (std::snprintf(full.get(), lib::kMaxPath, "%s/%s", dirPath, name.get()) >= static_cast<int>(lib::kMaxPath)) {
        continue;
      }
      if (lib::isDiskFilename(name.get())) {
        const bool hasState = lib::statePathFor(full.get(), state.get(), lib::kMaxPath) && Storage.exists(state.get());
        if (!lib::add(*library, name.get(), hasState, folder) && library->count >= lib::kMaxDisks) {
          LOG_INF(TAG, "library full at %d disks", lib::kMaxDisks);
        }
      } else if (lib::isRomFilename(name.get())) {
        switch (lib::romKindForSize(entry.fileSize())) {
          case lib::RomKind::Main:
            if (romPath[0] == '\0') std::snprintf(romPath, sizeof(romPath), "%s", full.get());
            break;
          case lib::RomKind::Disk: {
            // Which of the two boot PROMs it is, from its code.
            size_t got = 0;
            if (!readWholeFile(full.get(), prom.get(), apple2::Machine::kDiskRomBytes, got)) break;
            const bool thirteen = lib::isThirteenSectorProm(prom.get(), got, name.get());
            char* path = thirteen ? diskRom13Path : diskRomPath;
            if (path[0] == '\0') std::snprintf(path, lib::kMaxPath, "%s", full.get());
            break;
          }
          case lib::RomKind::None:
            break;
        }
      }
    }
  }
  basicHasState = Storage.exists(kBasicState);
#endif
  lib::sortByName(*library);
}

bool Apple2Activity::readWholeFile(const char* path, uint8_t* out, const size_t capacity, size_t& size) {
  size = 0;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file)) return false;
  const size_t total = file.fileSize();
  if (total == 0 || total > capacity) return false;
  while (size < total) {
    const size_t chunk = total - size < 16384 ? total - size : 16384;
    const int got = file.read(out + size, chunk);
    if (got <= 0) return false;
    size += static_cast<size_t>(got);
  }
  return true;
#else
  (void)path;
  (void)out;
  (void)capacity;
  return false;
#endif
}

// --- a session ---------------------------------------------------------------

bool Apple2Activity::start(const int disk) {
  error[0] = '\0';
  if (romPath[0] == '\0') {
    showError("NO APPLE II ROM IN /GAMES/APPLE2/.");
    return false;
  }
  void* place = appmem::alloc(sizeof(Machine));
  nib = static_cast<uint8_t*>(appmem::alloc(DiskII::kNibBytes));
  image = static_cast<uint8_t*>(appmem::alloc(DiskII::kNibBytes));
  frameNext = static_cast<uint8_t*>(appmem::alloc(apple2::video::kFrameBytes));
  frameShown = static_cast<uint8_t*>(appmem::alloc(apple2::video::kFrameBytes));
  if (place == nullptr || nib == nullptr || image == nullptr || frameNext == nullptr || frameShown == nullptr) {
    if (place != nullptr) appmem::release(place);
    freeSession();
    showError("NOT ENOUGH MEMORY FOR THE APPLE II.");
    return false;
  }
  machine = new (place) Machine();
  machine->disk().attachBuffer(nib);

  // The ROMs pass through the image buffer, which is free until a disk loads.
  size_t size = 0;
  if (!readWholeFile(romPath, image, DiskII::kNibBytes, size) || !machine->loadRom(image, size)) {
    freeSession();
    showError("THE APPLE II ROM COULD NOT BE READ. IT MUST BE A 12KB OR 16KB DUMP.");
    return false;
  }
  if (diskRomPath[0] != '\0' &&
      (!readWholeFile(diskRomPath, image, DiskII::kNibBytes, size) || !machine->loadDiskRom(image, size))) {
    LOG_ERR(TAG, "Disk II ROM unreadable: %s", diskRomPath);
  }
  if (diskRom13Path[0] != '\0' && (!readWholeFile(diskRom13Path, image, DiskII::kNibBytes, size) ||
                                   !machine->loadDiskRom(image, size, /*thirteen=*/true))) {
    LOG_ERR(TAG, "13-sector Disk II ROM unreadable: %s", diskRom13Path);
  }

  if (disk >= 0) {
    if (!insertDisk(disk) || !pickDiskRom()) {
      const std::string why = error;
      freeSession();
      showError(why.c_str());
      return false;
    }
    if (!lib::statePathFor(diskPath, statePath, sizeof(statePath))) statePath[0] = '\0';
  } else {
    currentDisk = -1;
    diskPath[0] = '\0';
    std::snprintf(title, sizeof(title), "%s", "APPLESOFT BASIC");
    std::snprintf(statePath, sizeof(statePath), "%s", kBasicState);
  }

  bool resumed = false;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (statePath[0] != '\0' && Storage.exists(statePath)) {
    const size_t want = Machine::stateSize();
    auto* blob = static_cast<uint8_t*>(appmem::alloc(want));
    if (blob != nullptr) {
      resumed = readWholeFile(statePath, blob, want, size) && machine->loadState(blob, size);
      appmem::release(blob);
    }
    if (!resumed) LOG_ERR(TAG, "Save state unreadable, starting fresh: %s", statePath);
  }
#endif
  if (!resumed) machine->powerOn();

  keyCount = kbd::build(false, keys, kbd::kMaxKeys);
  symbols = false;
  ctrl = false;
  frameValid = false;
  chromeShown = 0xFFFFFFFFu;
  lastFlushMs = millis();
  emuPaused.store(false);
  startEmuTask();
  if (emuTask == nullptr) {
    freeSession();
    showError("THE EMULATOR COULD NOT START.");
    return false;
  }
  goTo(Screen::Playing);
  return true;
}

bool Apple2Activity::insertDisk(const int disk) {
  if (library == nullptr || disk < 0 || disk >= library->count || machine == nullptr) return false;
  const char* name = library->disks[disk].name;
  if (!lib::pathFor(*library, disk, diskPath, sizeof(diskPath))) {
    std::snprintf(error, sizeof(error), "%s", "THE DISK'S NAME IS TOO LONG.");
    return false;
  }
  if (!readWholeFile(diskPath, image, DiskII::kNibBytes, imageSize)) {
    std::snprintf(error, sizeof(error), "%s", "THE DISK IMAGE COULD NOT BE READ.");
    return false;
  }
  const apple2::DiskFormat format = lib::formatFor(name, imageSize);
  if (format == apple2::DiskFormat::None || !machine->disk().insert(image, imageSize, format, false)) {
    std::snprintf(error, sizeof(error), "%s",
                  "NOT A 5.25-INCH DISK IMAGE. .DSK, .DO AND .PO MUST BE 143,360 BYTES; .D13 116,480; .NIB "
                  "232,960.");
    return false;
  }
  currentDisk = disk;
  std::snprintf(title, sizeof(title), "%s", name);
  return true;
}

bool Apple2Activity::pickDiskRom() {
  // A disk boots from the PROM of its own format: DOS 3.2's 13-sector disks
  // from the 13-sector PROM, everything else from the 16-sector one.
  const bool thirteen = machine->disk().thirteenSector();
  if (machine->hasDiskRom(thirteen)) {
    machine->selectDiskRom(thirteen);
    return true;
  }
  std::snprintf(error, sizeof(error), "%s",
                thirteen ? "THIS IS A 13-SECTOR DOS 3.2 DISK. IT BOOTS FROM THE 13-SECTOR DISK II BOOT ROM: PUT YOUR "
                           "OWN DUMP OF IT (A 256-BYTE .ROM FILE) IN /GAMES/APPLE2/."
                         : "THIS DISK BOOTS FROM THE 16-SECTOR DISK II BOOT ROM: PUT YOUR OWN DUMP OF IT (A "
                           "256-BYTE .ROM FILE) IN /GAMES/APPLE2/.");
  return false;
}

void Apple2Activity::stop(const bool save) {
  stopEmuTask();
  if (save && machine != nullptr) {
    flushDisk();
    if (!saveState()) LOG_ERR(TAG, "Saving the machine failed: %s", statePath);
  }
  freeSession();
}

void Apple2Activity::leaveGame(const bool keep) {
  // The render task may be drawing the menu; it never touches the machine
  // there, but the lock keeps the free from racing a late frame.
  RenderLock lock(*this);
  char forget[sizeof(statePath)] = {};
  if (!keep) {
    std::snprintf(forget, sizeof(forget), "%s", statePath);
    // What the program saved onto its disk stays; only the machine goes.
    stopEmuTask();
    flushDisk();
  }
  stop(/*save=*/keep);
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (forget[0] != '\0' && Storage.exists(forget)) Storage.remove(forget);
#endif
  lock.unlock();
  scanLibrary();
  goTo(Screen::Library);
}

void Apple2Activity::flushDisk() {
  if (machine == nullptr || image == nullptr || diskPath[0] == '\0') return;
  DiskII& drive = machine->disk();
  const uint64_t dirty = drive.dirtyTracks();
  if (dirty == 0) return;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  HalFile file;
  if (!Storage.openFileForUpdate(TAG, diskPath, file)) {
    LOG_ERR(TAG, "Cannot write the disk back: %s", diskPath);
    return;
  }
  const bool nibFormat = drive.diskFormat() == apple2::DiskFormat::Nib;
  const size_t trackBytes = static_cast<size_t>(drive.sectorsPerTrack()) * DiskII::kSectorBytes;
  auto* track = static_cast<uint8_t*>(nibFormat ? nullptr : appmem::alloc(trackBytes));
  for (int t = 0; t < DiskII::kTracks; ++t) {
    if (((dirty >> t) & 1u) == 0) continue;
    if (nibFormat) {
      if (file.seekSet(static_cast<size_t>(t) * DiskII::kTrackBytes)) {
        (void)file.write(drive.trackData(t), DiskII::kTrackBytes);
      }
      continue;
    }
    if (track == nullptr) break;
    uint16_t found = 0;
    if (!drive.decodeTrack(t, track, found)) continue;
    // Only sectors that decoded with a good checksum go back to the image: a
    // half-written track never overwrites good data with garbage.
    uint8_t* trackImage = image + static_cast<size_t>(t) * trackBytes;
    for (int s = 0; s < drive.sectorsPerTrack(); ++s) {
      if (found & (1u << s)) {
        std::memcpy(trackImage + s * DiskII::kSectorBytes, track + s * DiskII::kSectorBytes, DiskII::kSectorBytes);
      }
    }
    if (file.seekSet(static_cast<size_t>(t) * trackBytes)) {
      (void)file.write(trackImage, trackBytes);
    }
  }
  if (track != nullptr) appmem::release(track);
  file.flush();
  file.close();
#endif
  drive.clearDirty();
}

bool Apple2Activity::saveState() {
  if (machine == nullptr || statePath[0] == '\0') return false;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  const size_t size = Machine::stateSize();
  auto* blob = static_cast<uint8_t*>(appmem::alloc(size));
  if (blob == nullptr) return false;
  const size_t used = machine->saveState(blob, size);
  char temp[lib::kMaxPath + 8];
  bool ok = used == size && std::snprintf(temp, sizeof(temp), "%s.tmp", statePath) < static_cast<int>(sizeof(temp));
  if (ok) {
    // Written aside and moved into place, so a write cut short by a flat
    // battery leaves the previous state rather than half of a new one.
    HalFile file;
    ok = Storage.openFileForWrite(TAG, temp, file) && file.write(blob, used) == used;
    file.close();
    ok = ok && Storage.replaceFile(temp, statePath);
  }
  appmem::release(blob);
  return ok;
#else
  return false;
#endif
}

void Apple2Activity::freeSession() {
  if (machine != nullptr) {
    machine->~Machine();
    appmem::release(machine);
    machine = nullptr;
  }
  for (uint8_t** p : {&nib, &image, &frameNext, &frameShown}) {
    if (*p != nullptr) {
      appmem::release(*p);
      *p = nullptr;
    }
  }
  imageSize = 0;
  currentDisk = -1;
  diskPath[0] = '\0';
  statePath[0] = '\0';
  frameValid = false;
}

void Apple2Activity::showError(const char* text) {
  std::snprintf(error, sizeof(error), "%s", text != nullptr ? text : "");
  screen = Screen::Library;
  requestUpdate();
}

// --- the emulator task -------------------------------------------------------

void Apple2Activity::startEmuTask() {
  emuRun.store(true);
  emuStopped.store(false);
  // CPU 0, as the Game Boy runs: sharing CPU 1 with the render task slows the
  // panel's SPI streaming.
  if (xTaskCreatePinnedToCore(&Apple2Activity::emuTaskEntry, "Apple2Emu", 8192, this, 1, &emuTask, 0) != pdPASS) {
    LOG_ERR(TAG, "Could not start the emulator task");
    emuTask = nullptr;
    emuRun.store(false);
    emuStopped.store(true);
  }
}

void Apple2Activity::stopEmuTask() {
  if (emuTask == nullptr) return;
  emuRun.store(false);
  const unsigned long started = millis();
  while (!emuStopped.load() && millis() - started < 1000) delay(1);
  if (!emuStopped.load()) LOG_ERR(TAG, "Emulator task did not stop in time");
#ifdef SIMULATOR
  vTaskDelete(emuTask);
#endif
  emuTask = nullptr;
}

void Apple2Activity::emuTaskEntry(void* arg) {
  auto* self = static_cast<Apple2Activity*>(arg);
  self->emuTaskLoop();
  self->emuStopped.store(true);
#ifndef SIMULATOR
  vTaskDelete(nullptr);
#endif
}

void Apple2Activity::emuTaskLoop() {
  uint64_t last = nowMicros();
  int64_t owed = 0;
  while (emuRun.load()) {
    const uint64_t now = nowMicros();
    uint64_t elapsed = now - last;
    last = now;
    if (emuPaused.load() || machine == nullptr || machineLock == nullptr) {
      owed = 0;
      delay(5);
      continue;
    }
    // A long stall (a slow card write, a refresh hogging the bus) is not made
    // up in a burst: the machine simply loses that time.
    if (elapsed > 50000) elapsed = 50000;
    owed += static_cast<int64_t>(elapsed * Machine::kClockHz / 1000000u);
    xSemaphoreTake(machineLock, portMAX_DELAY);
    if (machine->disk().motorOn()) {
      // The disk is turning: run flat out, so a load takes a second or two
      // rather than the real machine's ten.
      const uint64_t until = now + kFastSliceUs;
      while (machine->disk().motorOn() && nowMicros() < until) machine->run(4000);
      owed = 0;
    } else if (owed > 0) {
      owed -= machine->run(static_cast<int>(owed));
    }
    xSemaphoreGive(machineLock);
    // Let CPU 0's idle task and its watchdog run.
    delay(1);
  }
}

// --- screens -------------------------------------------------------------------

void Apple2Activity::goTo(const Screen next) {
  screen = next;
  // The machine stands still while a menu is up, so nothing happens behind it.
  emuPaused.store(next != Screen::Playing);
  if (next == Screen::Playing) frameValid = false;
  requestUpdate();
}

void Apple2Activity::goBack() {
  switch (screen) {
    case Screen::Library:
      shelf::leave(renderer, mappedInput);
      return;
    case Screen::Playing:
      goTo(Screen::Menu);
      return;
    case Screen::Menu:
      // Back twice from a game is out of it, saved, as QUIT is; RESUME is the
      // menu's first row for going back in.
      if (machine != nullptr) {
        leaveGame(/*keep=*/true);
      } else {
        goTo(Screen::Library);
      }
      return;
    case Screen::Swap:
      error[0] = '\0';
      goTo(Screen::Menu);
      return;
  }
}

void Apple2Activity::fillLibraryModel(a2ui::LibraryModel& model) const {
  model.library = library;
  model.topRow = libraryTopRow;
  model.hasRom = romPath[0] != '\0';
  model.hasDiskRom = diskRomPath[0] != '\0' || diskRom13Path[0] != '\0';
  model.swapping = screen == Screen::Swap;
  model.basicHasState = basicHasState;
  model.error = error[0] != '\0' ? error : nullptr;
}

void Apple2Activity::openRow(const int row) {
  a2ui::LibraryModel model;
  fillLibraryModel(model);
  const int disk = a2ui::diskForRow(model, row);
  if (disk >= 0 && !model.hasDiskRom) return;
  if (screen == Screen::Swap) {
    if (disk < 0 || machine == nullptr) return;
    xSemaphoreTake(machineLock, portMAX_DELAY);
    flushDisk();
    const bool ok = insertDisk(disk);
    // A swap keeps the running program; the PROM only matters at the next
    // boot, so it follows the new disk when there is one for it.
    if (ok && machine->hasDiskRom(machine->disk().thirteenSector())) {
      machine->selectDiskRom(machine->disk().thirteenSector());
    }
    xSemaphoreGive(machineLock);
    if (!ok) {
      requestUpdate();  // the swap screen shows why
      return;
    }
    goTo(Screen::Playing);
    return;
  }
  (void)start(disk);
}

void Apple2Activity::handleMenuRow(const a2ui::MenuRow row) {
  switch (row) {
    case a2ui::MenuRow::Resume:
      goTo(Screen::Playing);
      return;
    case a2ui::MenuRow::SwapDisk:
      if (currentDisk < 0) return;
      libraryTopRow = 0;
      error[0] = '\0';
      goTo(Screen::Swap);
      return;
    case a2ui::MenuRow::Reset:
    case a2ui::MenuRow::Restart:
      if (machine == nullptr) return;
      xSemaphoreTake(machineLock, portMAX_DELAY);
      if (row == a2ui::MenuRow::Reset) {
        machine->reset();
      } else {
        machine->powerOn();
      }
      xSemaphoreGive(machineLock);
      goTo(Screen::Playing);
      return;
    case a2ui::MenuRow::Quit:
      leaveGame(/*keep=*/true);
      return;
    case a2ui::MenuRow::EndGame:
      leaveGame(/*keep=*/false);
      return;
    case a2ui::MenuRow::Count:
      return;
  }
}

void Apple2Activity::handlePlayingInput() {
  if (machine == nullptr) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenTapped(x, y)) goTo(Screen::Library);
    return;
  }
  // The two side keys: SPACE on the left, RETURN on the right.
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) machine->pressKey(' ');
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) machine->pressKey(Machine::kKeyReturn);

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (y >= lay::kStatusTop && y < lay::kStatusTop + lay::kStatusHeight && x >= lay::kMenuX) {
      goTo(Screen::Menu);
      return;
    }
    const kbd::Key* key = kbd::hit(keys, keyCount, x, y);
    if (key != nullptr) {
      if (key->code == kbd::kSym) {
        symbols = !symbols;
        keyCount = kbd::build(symbols, keys, kbd::kMaxKeys);
        requestUpdate();
      } else {
        const bool wasCtrl = ctrl;
        const uint8_t out = kbd::press(key->code, ctrl);
        if (out != 0) machine->pressKey(out);
        if (ctrl != wasCtrl) requestUpdate();
      }
    }
  }

  const unsigned long nowMs = millis();
  if (nowMs - lastVideoCheckMs >= kVideoCheckMs) {
    lastVideoCheckMs = nowMs;
    if (machine->takeVideoDirty()) requestUpdate();
  }
  if (nowMs - lastFlushMs >= kFlushEveryMs) {
    lastFlushMs = nowMs;
    if (machine->disk().dirtyTracks() != 0) {
      xSemaphoreTake(machineLock, portMAX_DELAY);
      flushDisk();
      xSemaphoreGive(machineLock);
    }
  }
  // The machine has its own task; leave CPU 1 to the render task.
  delay(2);
}

// FORK CHANGE (CrossRetro): one page step, from a side key, a swipe or the
// PREV / NEXT buttons alike.
void Apple2Activity::stepLibraryPage(const int step) {
  a2ui::LibraryModel model;
  fillLibraryModel(model);
  const int next = toybox::steppedTopRow(libraryTopRow, a2ui::libraryRowCount(model), a2ui::libraryRowsPerPage(), step);
  if (next != libraryTopRow) {
    libraryTopRow = next;
    requestUpdate();
  }
}

void Apple2Activity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  if (screen == Screen::Playing) {
    handlePlayingInput();
    return;
  }

  if (screen == Screen::Library || screen == Screen::Swap) {
    // The side keys page the list, as the shelf's own folders do, and so does
    // a vertical swipe (FORK CHANGE (CrossRetro): up for the next page, as the
    // Game Boy and Text Adventure lists do).
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    const bool forward =
        mappedInput.wasReleased(MappedInputManager::Button::Down) || swipe == MappedInputManager::SwipeDir::Up;
    const bool backward =
        mappedInput.wasReleased(MappedInputManager::Button::Up) || swipe == MappedInputManager::SwipeDir::Down;
    if (forward || backward) {
      stepLibraryPage(forward ? toybox::kPageNext : toybox::kPagePrev);
      return;
    }
  }

  freeink::ui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  const freeink::ui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case a2ui::ActionBack:
      goBack();
      return;
    case a2ui::ActionLibraryRow:
      openRow(event.value);
      return;
    case a2ui::ActionLibraryPage:
      stepLibraryPage(event.value);
      return;
    case a2ui::ActionMenuRow:
      handleMenuRow(static_cast<a2ui::MenuRow>(event.value));
      return;
    case a2ui::ActionDismiss:
      error[0] = '\0';
      requestUpdate();
      return;
    default:
      return;
  }
}

// --- drawing -------------------------------------------------------------------

void Apple2Activity::render(RenderLock&&) {
  renderer.setOrientation(GfxRenderer::Portrait);
  if (screen == Screen::Playing) {
    renderPlaying();
    return;
  }
  renderChrome();
}

void Apple2Activity::renderChrome() {
  namespace fui = freeink::ui;
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);
  if (screen == Screen::Menu) {
    a2ui::MenuModel model;
    model.title = title;
    model.hasDisk = currentDisk >= 0;
    a2ui::buildMenu(surface, model);
  } else {
    a2ui::LibraryModel model;
    fillLibraryModel(model);
    a2ui::buildLibrary(surface, model);
  }
  interactionsReady = true;
  toybox::reportOverflow(interactions, "Apple2");
  renderer.displayBuffer();
  // The play screen draws over the whole panel: coming back to it must redraw
  // everything, not only what changed.
  frameValid = false;
}

void Apple2Activity::renderPlaying() {
  if (machine == nullptr || frameNext == nullptr || frameShown == nullptr || machineLock == nullptr) {
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2 - 32, "APPLE II", true,
                              EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2 + 40, "Touch the screen to go back", true);
    renderer.displayBuffer();
    return;
  }
  xSemaphoreTake(machineLock, portMAX_DELAY);
  apple2::video::render(*machine, frameNext);
  xSemaphoreGive(machineLock);

  const uint32_t chrome = (symbols ? 1u : 0u) | (ctrl ? 2u : 0u) | (static_cast<uint32_t>(currentDisk + 1) << 2);
  if (frameValid && chrome == chromeShown && std::memcmp(frameNext, frameShown, apple2::video::kFrameBytes) == 0) {
    return;  // nothing on the panel would change
  }
  renderer.clearScreen();
  drawPicture(frameNext);
  drawStatus();
  drawKeyboard();
  const bool clean = !frameValid || (++refreshes % kCleanEvery) == 0;
  renderer.displayBuffer(clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  std::swap(frameNext, frameShown);
  frameValid = true;
  chromeShown = chrome;
}

void Apple2Activity::drawPicture(const uint8_t* frame) {
  namespace v = apple2::video;
  // Runs of lit dots become one rectangle each: a text screen is a few
  // thousand rectangles rather than tens of thousands of pixels.
  for (int y = 0; y < v::kHeight; ++y) {
    const int top = lay::kPictureTop + y * 2;
    int x = 0;
    while (x < v::kWidth) {
      if (!v::dotAt(frame, x, y)) {
        ++x;
        continue;
      }
      const int start = x;
      while (x < v::kWidth && v::dotAt(frame, x, y)) ++x;
      const int left = lay::dotX(start);
      renderer.fillRect(left, top, lay::dotX(x) - left, 2, true);
    }
  }
}

void Apple2Activity::drawStatus() {
  const int top = lay::kStatusTop;
  renderer.drawLine(0, top - 2, lay::kPanelWidth - 1, top - 2, true);
  const int textY = top + (lay::kStatusHeight - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  const std::string name = renderer.truncatedText(UI_10_FONT_ID, title, lay::kMenuX - 16, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, 8, textY, name.c_str(), true, EpdFontFamily::BOLD);
  renderer.fillRoundedRect(lay::kMenuX, top + 2, lay::kMenuW, lay::kStatusHeight - 4, 6, Color::Black);
  const int menuW = renderer.getTextWidth(UI_10_FONT_ID, "MENU", EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, lay::kMenuX + (lay::kMenuW - menuW) / 2, textY, "MENU", false, EpdFontFamily::BOLD);
}

void Apple2Activity::drawKeyboard() {
  const int lineH = renderer.getLineHeight(UI_12_FONT_ID);
  for (int i = 0; i < keyCount; ++i) {
    const kbd::Key& k = keys[i];
    if (k.code == kbd::kNone) continue;
    // A latched modifier is drawn filled, so the next key's meaning shows.
    const bool latched = (k.code == kbd::kCtrl && ctrl) || (k.code == kbd::kSym && symbols);
    if (latched) {
      renderer.fillRoundedRect(k.x, k.y, k.w, k.h, 8, Color::Black);
    } else {
      renderer.drawRoundedRect(k.x, k.y, k.w, k.h, 2, 8, true);
    }
    const int font = std::strlen(k.label) > 2 ? UI_10_FONT_ID : UI_12_FONT_ID;
    const int h = font == UI_12_FONT_ID ? lineH : renderer.getLineHeight(UI_10_FONT_ID);
    const int w = renderer.getTextWidth(font, k.label, EpdFontFamily::BOLD);
    renderer.drawText(font, k.x + (k.w - w) / 2, k.y + (k.h - h) / 2, k.label, !latched, EpdFontFamily::BOLD);
  }
}
