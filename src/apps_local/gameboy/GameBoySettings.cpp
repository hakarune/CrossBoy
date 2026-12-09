#include "GameBoySettings.h"

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
#include <HalStorage.h>
#include <Logging.h>
#endif

namespace gameboy {

namespace {
constexpr char kMagic[4] = {'I', 'B', 'G', 'S'};
}  // namespace

const char* settingsPath(const bool colour) {
  return colour ? "/.crosspoint/game_settings_gbc.bin" : "/.crosspoint/game_settings.bin";
}

const char* settingsTempPath(const bool colour) {
  return colour ? "/.crosspoint/game_settings_gbc.tmp" : "/.crosspoint/game_settings.tmp";
}

bool unpack(const uint8_t* bytes, const size_t count, Settings& out) {
  if (bytes == nullptr || count < kMinSettingsBytes) return false;
  for (size_t i = 0; i < sizeof(kMagic); ++i) {
    if (bytes[i] != static_cast<uint8_t>(kMagic[i])) return false;
  }
  const uint8_t version = bytes[4];
  if (version < 1 || version > kFormatVersion) return false;
  // A version claiming fields the buffer does not hold is a truncated file, and
  // a truncated file is refused WHOLE rather than read as far as it goes: a
  // half-read settings file is a set of preferences the player never chose.
  if (version >= 3 && count < kSettingsV3Bytes) return false;
  if (version >= 4 && count < kSettingsV4Bytes) return false;
  if (version >= 5 && count < kSettingsBytes) return false;

  // Parsed into a local and committed at the end.
  //
  // This is a GUARD, not a behaviour the tests can see: every refusal above
  // returns before a single field is written, so parsing straight into `out`
  // would behave identically today. Verified by mutation -- replacing this
  // local with a reference to `out` passes all 876 checks. It is kept because
  // the next refusal added to this function is likely to be a semantic one that
  // belongs after the parse (a usage table that contradicts itself, say), and
  // at that point a direct write would hand the caller half of a bad file as
  // its "defaults". Written down because a reader who deletes it will find
  // nothing that complains.
  Settings parsed;
  parsed.layout = bytes[5] <= 1 ? bytes[5] : 0;
  parsed.refresh = bytes[6] <= 2 ? bytes[6] : 0;
  parsed.touchControls = bytes[7] <= 1 ? bytes[7] : 1;
  parsed.bluetoothEnabled = (version >= 2 && count >= 9 && bytes[8] <= 1) ? bytes[8] : 0;
  parsed.showGameTitle = (version >= 4 && count >= kSettingsV4Bytes && bytes[17] <= 1) ? bytes[17] : 1;
  parsed.sideKeysSwapped =
      (version >= 5 && count >= kSettingsBytes && bytes[18] <= 1) ? bytes[18] : 0;
  parsed.controllerUsages = kDefaultControllerUsages;
  if (version >= 3) {
    for (size_t i = 0; i < parsed.controllerUsages.size(); ++i) {
      // A zero usage is "unset", not "usage 0": Ink-boy's own rule, and it is
      // what lets a V3 file written before a key was mapped keep the default
      // for that key rather than binding it to nothing.
      if (bytes[9 + i] != 0) parsed.controllerUsages[i] = bytes[9 + i];
    }
  }
  out = parsed;
  return true;
}

void pack(const Settings& settings, uint8_t* bytes) {
  if (bytes == nullptr) return;
  for (size_t i = 0; i < kSettingsBytes; ++i) bytes[i] = 0;
  for (size_t i = 0; i < sizeof(kMagic); ++i) bytes[i] = static_cast<uint8_t>(kMagic[i]);
  bytes[4] = kFormatVersion;
  bytes[5] = settings.layout <= 1 ? settings.layout : 0;
  bytes[6] = settings.refresh <= 2 ? settings.refresh : 0;
  bytes[7] = settings.touchControls != 0 ? 1 : 0;
  bytes[8] = settings.bluetoothEnabled != 0 ? 1 : 0;
  for (size_t i = 0; i < settings.controllerUsages.size(); ++i) {
    bytes[9 + i] = settings.controllerUsages[i];
  }
  bytes[17] = settings.showGameTitle != 0 ? 1 : 0;
  bytes[18] = settings.sideKeysSwapped != 0 ? 1 : 0;
}

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)

bool load(Settings& settings, const bool colour) {
  const char* path = settingsPath(colour);
  if (!Storage.exists(path)) return false;

  // HalFile, not a raw FsFile: every SD access in this fork goes through the
  // mutex-wrapping handle. See the note in the header.
  HalFile file;
  if (!Storage.openFileForRead("GBSET", path, file)) return false;
  uint8_t bytes[kSettingsBytes] = {};
  const int count = file.read(bytes, sizeof(bytes));
  // No explicit close: DESTRUCTOR_CLOSES_FILE=1 means HalFile closes at scope
  // exit, and AGENTS.md says not to add one for a local.
  if (count <= 0) return false;
  return unpack(bytes, static_cast<size_t>(count), settings);
}

bool save(const Settings& settings, const bool colour) {
  (void)Storage.mkdir("/.crosspoint");
  uint8_t bytes[kSettingsBytes];
  pack(settings, bytes);

  const char* tempPath = settingsTempPath(colour);
  const char* finalPath = settingsPath(colour);

  // Temp file then rename. openFileForWrite carries O_TRUNC, so writing the
  // real file in place would empty it at open and power lost in that window
  // would leave nothing at all.
  bool written = false;
  {
    HalFile file;
    if (!Storage.openFileForWrite("GBSET", tempPath, file)) {
      LOG_ERR("GBSET", "Could not open %s", tempPath);
      return false;
    }
    // write() answers in size_t and flush() answers nothing, so the byte count
    // is the whole test. ConnectionsActivity::saveResult() is the reference for
    // this sequence.
    written = file.write(bytes, sizeof(bytes)) == sizeof(bytes);
    file.flush();
    // The handle is released here, before the rename below: a rename over a
    // file still open is how the promote step fails on some cards.
  }
  if (!written) {
    Storage.remove(tempPath);
    LOG_ERR("GBSET", "Could not write %s", tempPath);
    return false;
  }

  Storage.remove(finalPath);
  if (!Storage.rename(tempPath, finalPath)) {
    LOG_ERR("GBSET", "Could not promote %s to %s", tempPath, finalPath);
    return false;
  }
  return true;
}

#endif

}  // namespace gameboy
