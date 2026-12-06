// The Game Boy app's freestanding halves: the cartridge header, the save paths,
// and the settings file format.
//
// These are the parts of the app that decide something, lifted out of the
// activity so they can be checked without a card or a panel. Each failure they
// guard against is quiet on the device: a wrong bank count reads the wrong
// number of bytes off the card, a wrong save path writes over somebody else's
// save, and a settings file that fails to load silently resets every
// preference the player set.

#include <cstdio>
#include <cstring>
#include <string>

#include "GameBoyRom.h"
#include "GameBoySettings.h"

using namespace gameboy;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

std::string savePathOf(const char* rom) {
  char out[kMaxPathLength] = {};
  if (!saveFilePathFor(rom, out, sizeof(out))) return "<refused>";
  return out;
}

void testRomBankCountsFollowPeanutsTable() {
  // Codes 0..8 are 2 banks doubling to 512, which is 32KB to 8MB.
  CHECK(romBankCountFromCode(0) == 2);
  CHECK(romBankCountFromCode(1) == 4);
  CHECK(romBankCountFromCode(4) == 32);
  CHECK(romBankCountFromCode(8) == 512);
  CHECK(romSizeFromCode(0) == 32u * 1024u);
  CHECK(romSizeFromCode(4) == 512u * 1024u);
  // Above 8 is refused rather than guessed: the count decides how many bytes
  // are read off the card, and a guess too large reads past the file.
  for (int code = 9; code < 256; ++code) {
    CHECK(romBankCountFromCode(static_cast<uint8_t>(code)) == 0);
    CHECK(romSizeFromCode(static_cast<uint8_t>(code)) == 0);
  }
}

void testOnlyBatteryBackedCartsAreWorthSaving() {
  const uint8_t backed[] = {0x03, 0x06, 0x09, 0x0F, 0x10, 0x13, 0x1B, 0x1E};
  for (const uint8_t type : backed) CHECK(isBatteryBackedCart(type));
  // Everything else is not. Checked exhaustively rather than by sample, because
  // a type wrongly called battery-backed writes a .sav no game reads, and one
  // wrongly called not loses the player's progress.
  for (int type = 0; type < 256; ++type) {
    bool expected = false;
    for (const uint8_t b : backed) {
      if (b == type) expected = true;
    }
    CHECK(isBatteryBackedCart(static_cast<uint8_t>(type)) == expected);
  }
  // The two commonest plain types, named so the list is readable:
  CHECK(!isBatteryBackedCart(0x00));  // ROM only
  CHECK(!isBatteryBackedCart(0x01));  // MBC1, no RAM
  CHECK(!isBatteryBackedCart(0x11));  // MBC3, no battery
}

void testTheHeaderDecidesWhetherAGameWantsColour() {
  CHECK(headerWantsColour(0x80));  // CGB compatible
  CHECK(headerWantsColour(0xC0));  // CGB only
  CHECK(!headerWantsColour(0x00));
  CHECK(!headerWantsColour(0x7F));
  // The extension is the player's filename; the flag is the cartridge's own
  // answer. A CGB game saved as .gb must still reach the colour core, which is
  // why these are two separate questions.
  CHECK(!isColourRomFilename("ZELDA.gb"));
  CHECK(headerWantsColour(0x80));
}

void testSavePathsSitBesideTheRom() {
  CHECK(savePathOf("/Games/GB/ZELDA.gb") == "/Games/GB/ZELDA.sav");
  CHECK(savePathOf("/Games/GB/MARIO.gbc") == "/Games/GB/MARIO.sav");
  CHECK(savePathOf("ZELDA.gb") == "ZELDA.sav");
  // No extension at all: the save is appended, not substituted.
  CHECK(savePathOf("/Games/GB/ZELDA") == "/Games/GB/ZELDA.sav");

  // THE TRAP. A dot in a DIRECTORY name with no extension on the file. A naive
  // find_last_of('.') replaces from the directory's dot and writes
  // "/Games/v1.sav", which is a different file in a different folder.
  CHECK(savePathOf("/Games/v1.0/MARIO") == "/Games/v1.0/MARIO.sav");
  // And with an extension, the file's own dot is the one that counts.
  CHECK(savePathOf("/Games/v1.0/MARIO.gb") == "/Games/v1.0/MARIO.sav");

  // A dotfile keeps its name and gains .sav, rather than becoming "/Games/.sav"
  // which would collide for every dotfile in the folder.
  CHECK(savePathOf("/Games/.hidden") == "/Games/.hidden.sav");

  // Refusals, each of which would otherwise write somewhere unintended.
  CHECK(savePathOf("") == "<refused>");
  CHECK(savePathOf(nullptr) == "<refused>");

  // The bound is enforced, not asserted after the fact.
  std::string deep = "/Games/";
  while (deep.size() < kMaxPathLength) deep += "x";
  CHECK(savePathOf(deep.c_str()) == "<refused>");
  char small[8] = {};
  CHECK(!saveFilePathFor("/Games/GB/ZELDA.gb", small, sizeof(small)));
  CHECK(small[0] == '\0');
}

void testTheTempAndBackupPathsHangOffTheSave() {
  char temp[kMaxPathLength] = {};
  char backup[kMaxPathLength] = {};
  CHECK(tempSavePathFor("/Games/GB/ZELDA.sav", temp, sizeof(temp)));
  CHECK(std::string(temp) == "/Games/GB/ZELDA.sav.tmp");
  CHECK(backupSavePathFor("/Games/GB/ZELDA.sav", backup, sizeof(backup)));
  CHECK(std::string(backup) == "/Games/GB/ZELDA.sav.bak");
  // All three are distinct, which is the point: the save sequence writes the
  // temp, keeps the old one as the backup, and promotes.
  CHECK(std::string(temp) != std::string(backup));

  CHECK(!tempSavePathFor("", temp, sizeof(temp)));
  CHECK(temp[0] == '\0');
  CHECK(!tempSavePathFor(nullptr, temp, sizeof(temp)));
  char small[8] = {};
  CHECK(!tempSavePathFor("/Games/GB/ZELDA.sav", small, sizeof(small)));
}

void testOnlyGbAndGbcFilesAreOffered() {
  CHECK(isRomFilename("ZELDA.gb"));
  CHECK(isRomFilename("ZELDA.gbc"));
  // Case-insensitive: a card written on a desktop holds ".GB".
  CHECK(isRomFilename("ZELDA.GB"));
  CHECK(isRomFilename("ZELDA.GbC"));
  CHECK(isColourRomFilename("ZELDA.GBC"));
  CHECK(!isColourRomFilename("ZELDA.GB"));

  // A card holds box art, readmes and saves beside the games, and none of them
  // may appear in the library.
  CHECK(!isRomFilename("ZELDA.sav"));
  CHECK(!isRomFilename("ZELDA.sav.tmp"));
  CHECK(!isRomFilename("ZELDA.png"));
  CHECK(!isRomFilename("README.txt"));
  CHECK(!isRomFilename("ZELDA.gba"));  // a different console
  CHECK(!isRomFilename("ZELDA"));
  // The extension alone is not a game, which is what the length guard is for.
  CHECK(!isRomFilename(".gb"));
  CHECK(!isRomFilename(".gbc"));
  CHECK(!isRomFilename(""));
  CHECK(!isRomFilename(nullptr));
}

void testTheTitleComesOffTheHeaderAndIsPrintable() {
  uint8_t header[kRomHeaderSize] = {};
  char out[24] = {};

  // A plain 16-byte name, NUL padded.
  std::memcpy(header + 0x134, "ZELDA", 5);
  CHECK(romTitleFromHeader(header, sizeof(header), out, sizeof(out)));
  CHECK(std::string(out) == "ZELDA");

  // Space padding is trimmed, so a band does not draw trailing blanks.
  std::memset(header + 0x134, 0, 16);
  std::memcpy(header + 0x134, "MARIO GOLF     ", 15);
  CHECK(romTitleFromHeader(header, sizeof(header), out, sizeof(out)));
  CHECK(std::string(out) == "MARIO GOLF");

  // A CGB cartridge puts the manufacturer code and the CGB flag in the last
  // bytes of the title field, so reading all sixteen appends binary. A
  // non-printable byte ends the title instead of being drawn.
  std::memset(header + 0x134, 0, 16);
  std::memcpy(header + 0x134, "POKEMON", 7);
  header[0x134 + 7] = 0x80;
  CHECK(romTitleFromHeader(header, sizeof(header), out, sizeof(out)));
  CHECK(std::string(out) == "POKEMON");

  // Nothing printable: the caller falls back to a generic name rather than
  // drawing control characters.
  std::memset(header + 0x134, 0, 16);
  CHECK(!romTitleFromHeader(header, sizeof(header), out, sizeof(out)));
  CHECK(out[0] == '\0');
  std::memset(header + 0x134, 0x01, 16);
  CHECK(!romTitleFromHeader(header, sizeof(header), out, sizeof(out)));

  // A full sixteen printable bytes fits, and the output is still terminated.
  std::memcpy(header + 0x134, "ABCDEFGHIJKLMNOP", 16);
  CHECK(romTitleFromHeader(header, sizeof(header), out, sizeof(out)));
  CHECK(std::string(out) == "ABCDEFGHIJKLMNOP");
  CHECK(std::strlen(out) == 16);

  // A short buffer truncates rather than overruns.
  char tiny[4] = {};
  CHECK(romTitleFromHeader(header, sizeof(header), tiny, sizeof(tiny)));
  CHECK(std::string(tiny) == "ABC");
  // And a header shorter than the real one is refused: there is nothing to read.
  CHECK(!romTitleFromHeader(header, 8, out, sizeof(out)));
  CHECK(!romTitleFromHeader(nullptr, sizeof(header), out, sizeof(out)));
}

// --- the settings file -----------------------------------------------------

void testSettingsRoundTrip() {
  Settings in;
  in.layout = 1;
  in.refresh = 2;
  in.touchControls = 0;
  in.bluetoothEnabled = 1;
  in.showGameTitle = 0;
  in.controllerUsages = {{1, 2, 3, 4, 5, 6, 7, 8}};

  uint8_t bytes[kSettingsBytes] = {};
  pack(in, bytes);
  Settings out;
  CHECK(unpack(bytes, sizeof(bytes), out));
  CHECK(out.layout == 1);
  CHECK(out.refresh == 2);
  CHECK(out.touchControls == 0);
  CHECK(out.bluetoothEnabled == 1);
  CHECK(out.showGameTitle == 0);
  CHECK(out.controllerUsages == in.controllerUsages);
  // What pack writes is V4, which is what this build reads.
  CHECK(bytes[4] == kFormatVersion);
  CHECK(bytes[0] == 'I' && bytes[1] == 'B' && bytes[2] == 'G' && bytes[3] == 'S');
}

void testAnOlderFileStillLoads() {
  // V1: eight bytes, no Bluetooth, no usages, no title flag. An upgrade must
  // read it rather than throw a year of preferences away.
  uint8_t v1[kMinSettingsBytes] = {'I', 'B', 'G', 'S', 1, 1, 1, 0};
  Settings out;
  CHECK(unpack(v1, sizeof(v1), out));
  CHECK(out.layout == 1);
  CHECK(out.refresh == 1);
  CHECK(out.touchControls == 0);
  // The fields V1 does not carry come back as their defaults, not as zero.
  CHECK(out.bluetoothEnabled == 0);
  CHECK(out.showGameTitle == 1);
  CHECK(out.controllerUsages == kDefaultControllerUsages);

  // V2 adds the Bluetooth byte.
  uint8_t v2[9] = {'I', 'B', 'G', 'S', 2, 0, 0, 1, 1};
  Settings two;
  CHECK(unpack(v2, sizeof(v2), two));
  CHECK(two.bluetoothEnabled == 1);
  CHECK(two.showGameTitle == 1);
  CHECK(two.controllerUsages == kDefaultControllerUsages);

  // V3 adds the usages, and a ZERO usage means "unset" rather than usage 0, so
  // a key mapped to nothing keeps its default instead of being unbindable.
  uint8_t v3[17] = {'I', 'B', 'G', 'S', 3, 0, 0, 1, 0, 0x11, 0, 0x33, 0, 0, 0, 0, 0};
  Settings three;
  CHECK(unpack(v3, sizeof(v3), three));
  CHECK(three.controllerUsages[0] == 0x11);
  CHECK(three.controllerUsages[1] == kDefaultControllerUsages[1]);
  CHECK(three.controllerUsages[2] == 0x33);
  CHECK(three.controllerUsages[7] == kDefaultControllerUsages[7]);
}

void testACorruptSettingsFileIsRefusedWhole() {
  Settings good;
  good.layout = 1;
  uint8_t bytes[kSettingsBytes] = {};
  pack(good, bytes);

  // A refusal must leave the caller's settings UNTOUCHED, because the caller's
  // settings are the defaults it will then use.
  const auto refusedLeavesDefaults = [](const uint8_t* buf, const size_t n) {
    Settings out;
    out.layout = 0;
    out.showGameTitle = 1;
    const bool ok = unpack(buf, n, out);
    return !ok && out.layout == 0 && out.showGameTitle == 1;
  };

  {  // Wrong magic.
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, bytes, sizeof(bad));
    bad[0] = 'X';
    CHECK(refusedLeavesDefaults(bad, sizeof(bad)));
  }
  {  // Version 0, and a version from the future.
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, bytes, sizeof(bad));
    bad[4] = 0;
    CHECK(refusedLeavesDefaults(bad, sizeof(bad)));
    bad[4] = kFormatVersion + 1;
    CHECK(refusedLeavesDefaults(bad, sizeof(bad)));
  }
  {  // A V4 header on a buffer too short to hold V4's fields: truncated, so
     // refused whole rather than read as far as it goes.
    uint8_t bad[12];
    std::memcpy(bad, bytes, sizeof(bad));
    CHECK(refusedLeavesDefaults(bad, sizeof(bad)));
  }
  {  // Shorter than any version.
    CHECK(refusedLeavesDefaults(bytes, 4));
    CHECK(refusedLeavesDefaults(bytes, 0));
  }
  CHECK(refusedLeavesDefaults(nullptr, kSettingsBytes));

  // Out-of-range VALUES are clamped rather than refused: the file is structurally
  // sound and a bad enum is one setting, not a reason to lose all of them.
  uint8_t odd[kSettingsBytes];
  std::memcpy(odd, bytes, sizeof(odd));
  odd[5] = 9;  // layout
  odd[6] = 9;  // refresh
  odd[7] = 9;  // touchControls
  Settings out;
  CHECK(unpack(odd, sizeof(odd), out));
  CHECK(out.layout == 0);
  CHECK(out.refresh == 0);
  CHECK(out.touchControls == 1);
}

void testTheTwoProfilesAreSeparateFiles() {
  // A colour game and a monochrome one keep their own layout, so the paths must
  // differ and neither may be empty.
  CHECK(std::string(settingsPath(true)) != std::string(settingsPath(false)));
  CHECK(std::string(settingsTempPath(true)) != std::string(settingsTempPath(false)));
  // The temp is never the real file, or a failed write would destroy the saved
  // settings instead of leaving them.
  CHECK(std::string(settingsTempPath(true)) != std::string(settingsPath(true)));
  CHECK(std::string(settingsTempPath(false)) != std::string(settingsPath(false)));
  // All four live under the reader's own directory.
  for (const char* p : {settingsPath(true), settingsPath(false), settingsTempPath(true), settingsTempPath(false)}) {
    CHECK(std::string(p).rfind("/.crosspoint/", 0) == 0);
  }
}

// PLAN.md item 4 strips every fast-refresh path and asks that the structure
// survive for item 6. The `refresh` field is that structure: it still round
// trips, so a card written by Ink-boy keeps its value and item 6 can read it.
void testTheRefreshFieldSurvivesForItemSix() {
  for (uint8_t value = 0; value <= 2; ++value) {
    Settings in;
    in.refresh = value;
    uint8_t bytes[kSettingsBytes] = {};
    pack(in, bytes);
    Settings out;
    CHECK(unpack(bytes, sizeof(bytes), out));
    CHECK(out.refresh == value);
  }
}

}  // namespace

int main() {
  testRomBankCountsFollowPeanutsTable();
  testOnlyBatteryBackedCartsAreWorthSaving();
  testTheHeaderDecidesWhetherAGameWantsColour();
  testSavePathsSitBesideTheRom();
  testTheTempAndBackupPathsHangOffTheSave();
  testOnlyGbAndGbcFilesAreOffered();
  testTheTitleComesOffTheHeaderAndIsPrintable();

  testSettingsRoundTrip();
  testAnOlderFileStillLoads();
  testACorruptSettingsFileIsRefusedWhole();
  testTheTwoProfilesAreSeparateFiles();
  testTheRefreshFieldSurvivesForItemSix();

  std::printf("gameboy app logic: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
