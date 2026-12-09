#pragma once

// The Game Boy app's own settings, and the one place its file format is
// decided.
//
// Split in two on purpose, the shape docs/building-apps.md prescribes for
// anything that outlives a session:
//
//   * `pack()` and `unpack()` are FREESTANDING -- no storage, no renderer -- so
//     the round trip and every rejection are host-testable
//     (host-tests/gameboy). A settings file that silently fails to load costs a
//     player every preference they set, and that failure looks like nothing at
//     all on the device.
//   * `load()` and `save()` touch the card, and only they do.
//
// Ported from Ink-boy's GameBoySettingsStore.h. Two deliberate changes:
//
//   * Ink-boy opens the file with a raw SdFat `FsFile`. This fork may not:
//     AGENTS.md is explicit that every SD access goes through `HalFile`, which
//     takes `storageMutex`, because SdFat tracks SPI bus state in an
//     unsynchronised bool and two tasks in it can panic the device (SdFat
//     issue #518). The Game Boy app runs the emulator on its own task, so this
//     is not a theoretical concern here.
//   * `save()` writes to a temp file and renames, which Ink-boy already did.
//     Kept because `openFileForWrite` carries `O_TRUNC`: writing in place
//     empties the file at open, so power lost in that window leaves nothing.

#include <array>
#include <cstddef>
#include <cstdint>

namespace gameboy {

// HID keyboard usage IDs: Up, Down, Left, Right, A, B, Start, Select. Ink-boy's
// defaults, kept byte for byte so a card written by Ink-boy still reads here.
constexpr std::array<uint8_t, 8> kDefaultControllerUsages{{0x52, 0x51, 0x50, 0x4F, 0x1B, 0x1D, 0x28, 0x29}};

struct Settings {
  // 0 portrait (the handheld arrangement, game above the controls), 1 landscape.
  uint8_t layout = 0;
  // 0 never set, 1 stock (explicitly off), 2 fast-if-supported.
  //
  // 2 is Turbo enabled; 1 is Turbo disabled. Both non-zero values mean the
  // player has seen the warning, so Cancel and turning Turbo off do not raise
  // it again on the next launch. 0 is the default for a card that has never
  // answered the warning.
  uint8_t refresh = 0;
  uint8_t touchControls = 1;
  uint8_t bluetoothEnabled = 0;
  uint8_t showGameTitle = 1;
  // Swap the two side keys between A/B and B/A. Persisted so the setting does
  // not reset every time the app is entered.
  uint8_t sideKeysSwapped = 0;
  std::array<uint8_t, 8> controllerUsages = kDefaultControllerUsages;
};

// The wire format. V1 was 8 bytes, V2 added the Bluetooth flag, V3 the HID
// usages, V4 the title visibility and V5 the side-key swap; this writes V5 and
// reads all five, which is what keeps a card written by an older build
// loadable. Versioning the file and accepting the older version rather than
// rejecting it is the rule docs/building-apps.md gives, and an upgrade that
// threw the file away would silently reset every preference.
constexpr uint8_t kFormatVersion = 5;
constexpr size_t kSettingsV3Bytes = 17;
constexpr size_t kSettingsV4Bytes = 18;
constexpr size_t kSettingsBytes = 19;
// The shortest buffer any accepted version occupies.
constexpr size_t kMinSettingsBytes = 8;

// Read `count` bytes into `out`. Returns false and leaves `out` untouched when
// the buffer is not a settings file this build understands; the caller then
// keeps its defaults, which is the whole fallback.
//
// Freestanding: no storage, no logging.
bool unpack(const uint8_t* bytes, size_t count, Settings& out);

// Write `settings` as V5. `bytes` must hold kSettingsBytes.
void pack(const Settings& settings, uint8_t* bytes);

// Where the two profiles live. A colour game and a monochrome one keep separate
// settings, because the layout a player wants differs between them: Ink-boy's
// arrangement and paths, kept so an existing card is not orphaned.
const char* settingsPath(bool colour);
const char* settingsTempPath(bool colour);

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
// The card. Both leave `settings` alone and answer false on any failure, so a
// missing or corrupt file is the defaults rather than an error the player has
// to understand.
bool load(Settings& settings, bool colour);
bool save(const Settings& settings, bool colour);
#endif

}  // namespace gameboy
