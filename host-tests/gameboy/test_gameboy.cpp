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

#include "GameBoyLibrary.h"
#include "GameBoyRom.h"
#include "GameBoySaveSlots.h"
#include "GameBoySettings.h"
#include "GameBoyTurbo.h"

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

void testAnInterruptedSaveIsLoadedFromWhatItLeft() {
  // Every state the write / stage / promote / remove sequence can stop in.
  // Nothing written yet, or a first save that died mid-write: a new game.
  CHECK(saveSourceFor(false, false, false) == SaveSource::None);
  // Finished, or stopped after the promote with the backup still there.
  CHECK(saveSourceFor(true, false, false) == SaveSource::Main);
  CHECK(saveSourceFor(true, false, true) == SaveSource::Main);
  // A later temp that never finished, or finished but was never staged: the
  // save is still the newest complete copy.
  CHECK(saveSourceFor(true, true, false) == SaveSource::Main);
  CHECK(saveSourceFor(true, true, true) == SaveSource::Main);
  // Power lost between the two renames: the save is gone, the temp is the
  // newest copy and the backup the one before it.
  CHECK(saveSourceFor(false, true, true) == SaveSource::Temp);
  // A first save that died before its only rename.
  CHECK(saveSourceFor(false, true, false) == SaveSource::Temp);
  // The temp is unusable but the staged backup survived: the previous save,
  // never zeros.
  CHECK(saveSourceFor(false, false, true) == SaveSource::Backup);
}

void testTheTwoSlotsHaveTheirOwnFiles() {
  char autoPath[kMaxPathLength] = {};
  char record[kMaxPathLength] = {};
  // SAVE stays `.sav`, the file other emulators read; AUTO-SAVE sits beside it.
  CHECK(autoSavePathFor("/Games/GB/ZELDA.sav", autoPath, sizeof(autoPath)));
  CHECK(std::string(autoPath) == "/Games/GB/ZELDA.auto.sav");
  CHECK(slotRecordPathFor("/Games/GB/ZELDA.sav", record, sizeof(record)));
  CHECK(std::string(record) == "/Games/GB/ZELDA.sav.slots");
  // Each slot gets its own temp and backup, so the two never share a file.
  char autoTemp[kMaxPathLength] = {};
  char autoBackup[kMaxPathLength] = {};
  CHECK(tempSavePathFor(autoPath, autoTemp, sizeof(autoTemp)));
  CHECK(backupSavePathFor(autoPath, autoBackup, sizeof(autoBackup)));
  CHECK(std::string(autoTemp) == "/Games/GB/ZELDA.auto.sav.tmp");
  CHECK(std::string(autoBackup) == "/Games/GB/ZELDA.auto.sav.bak");
  // A path that is not a .sav still gets a distinct slot rather than a clash.
  CHECK(autoSavePathFor("/Games/GB/ZELDA", autoPath, sizeof(autoPath)));
  CHECK(std::string(autoPath) == "/Games/GB/ZELDA.auto");
  CHECK(!autoSavePathFor("", autoPath, sizeof(autoPath)));
  CHECK(autoPath[0] == '\0');
  CHECK(!autoSavePathFor(nullptr, autoPath, sizeof(autoPath)));
  char small[12] = {};
  CHECK(!autoSavePathFor("/Games/GB/ZELDA.sav", small, sizeof(small)));
}

void testTheSlotRecordSaysWhichIsNewer() {
  SlotRecord record;
  // No record (saves from before slots): SAVE, the deliberate one.
  CHECK(newerSlot(record) == SaveSlot::Save);
  stampSlot(record, SaveSlot::Auto, 1765400000U);
  CHECK(newerSlot(record) == SaveSlot::Auto);
  stampSlot(record, SaveSlot::Save, 1765400100U);
  CHECK(newerSlot(record) == SaveSlot::Save);
  // The clock is not what decides: an autosave stamped with an unset clock is
  // still newer than a save made earlier with a real one.
  stampSlot(record, SaveSlot::Auto, 0);
  CHECK(newerSlot(record) == SaveSlot::Auto);
  CHECK(record.slot[slotIndex(SaveSlot::Auto)].seq > record.slot[slotIndex(SaveSlot::Save)].seq);

  uint8_t bytes[kSlotRecordBytes] = {};
  packSlotRecord(record, bytes);
  SlotRecord back;
  CHECK(unpackSlotRecord(bytes, sizeof(bytes), back));
  for (size_t i = 0; i < kSaveSlotCount; ++i) {
    CHECK(back.slot[i].seq == record.slot[i].seq);
    CHECK(back.slot[i].time == record.slot[i].time);
  }
  // Short, mislabelled or from a newer build: refused whole, output untouched.
  SlotRecord untouched;
  untouched.slot[0].seq = 77;
  CHECK(!unpackSlotRecord(bytes, sizeof(bytes) - 1, untouched));
  uint8_t wrong[kSlotRecordBytes];
  std::memcpy(wrong, bytes, sizeof(wrong));
  wrong[0] = 'X';
  CHECK(!unpackSlotRecord(wrong, sizeof(wrong), untouched));
  std::memcpy(wrong, bytes, sizeof(wrong));
  wrong[4] = kSlotRecordVersion + 1;
  CHECK(!unpackSlotRecord(wrong, sizeof(wrong), untouched));
  CHECK(!unpackSlotRecord(nullptr, sizeof(bytes), untouched));
  CHECK(untouched.slot[0].seq == 77);

  CHECK(!saveTimeIsPlausible(0));
  CHECK(!saveTimeIsPlausible(946684800U));  // 2000-01-01, an unset clock
  CHECK(saveTimeIsPlausible(1765400000U));
}

void testTheGameAsksOnlyWhenBothSlotsDiffer() {
  CHECK(slotPlanFor(false, false, false) == SlotPlan::NewGame);
  CHECK(slotPlanFor(true, false, false) == SlotPlan::LoadSave);
  CHECK(slotPlanFor(false, true, false) == SlotPlan::LoadAuto);
  // Identical bytes: nothing to choose between, so no question.
  CHECK(slotPlanFor(true, true, true) == SlotPlan::LoadSave);
  CHECK(slotPlanFor(true, true, false) == SlotPlan::Ask);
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

// --- the ROM library ------------------------------------------------------

void testOnlyRomsJoinTheLibrary() {
  Library lib;
  CHECK(addRom(lib, "ZELDA.gb", false));
  CHECK(addRom(lib, "MARIO.gbc", true));
  CHECK(lib.count == 2);
  CHECK(lib.roms[1].colour);
  CHECK(lib.roms[1].hasSave);
  CHECK(!lib.roms[0].colour);

  // A card holds saves, art and readmes beside the games, and none of them may
  // appear as something to play.
  CHECK(!addRom(lib, "ZELDA.sav", false));
  CHECK(!addRom(lib, "cover.png", false));
  CHECK(!addRom(lib, "README.txt", false));
  CHECK(!addRom(lib, "", false));
  CHECK(!addRom(lib, nullptr, false));
  CHECK(lib.count == 2);

  // The same name twice does not double the row.
  CHECK(!addRom(lib, "ZELDA.gb", false));
  CHECK(!addRom(lib, "zelda.GB", false));
  CHECK(lib.count == 2);

  // A name too long for the row is refused rather than truncated into a
  // different filename.
  std::string huge(kMaxRomName + 4, 'x');
  huge += ".gb";
  CHECK(!addRom(lib, huge.c_str(), false));

  // The bound holds, and reaching it is not an error.
  Library full;
  for (int i = 0; i < kMaxRoms + 10; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "GAME%03d.gb", i);
    addRom(full, name, false);
  }
  CHECK(full.count == kMaxRoms);
}

void testTheListIsAlphabeticalWhateverOrderTheCardGivesIt() {
  Library lib;
  // A FAT directory walk arrives in creation order, which is neither
  // alphabetical nor stable, so a list drawn from it moves games between rows.
  CHECK(addRom(lib, "zelda.gb", false));
  CHECK(addRom(lib, "Mario.gbc", false));
  CHECK(addRom(lib, "ALLEYWAY.gb", false));
  sortByName(lib);
  CHECK(std::string(lib.roms[0].name) == "ALLEYWAY.gb");
  CHECK(std::string(lib.roms[1].name) == "Mario.gbc");
  CHECK(std::string(lib.roms[2].name) == "zelda.gb");

  // Sorting invalidates any index taken before it, so Continue is cleared and
  // must be resolved again by name. Enforced rather than left to a convention.
  CHECK(lib.continueIndex == -1);
}

void testContinueIsResolvedByNameNotByIndex() {
  Library lib;
  addRom(lib, "ZELDA.gb", true);
  addRom(lib, "MARIO.gbc", false);
  sortByName(lib);
  CHECK(resolveContinue(lib, "ZELDA.gb"));
  const int zelda = lib.continueIndex;
  CHECK(zelda >= 0);
  CHECK(std::string(lib.roms[zelda].name) == "ZELDA.gb");

  // A game added to the card shifts every index, which is exactly why the
  // remembered value is a NAME. Re-scanning still continues the same game.
  Library grown;
  addRom(grown, "ZELDA.gb", true);
  addRom(grown, "MARIO.gbc", false);
  addRom(grown, "ALLEYWAY.gb", false);
  sortByName(grown);
  CHECK(resolveContinue(grown, "ZELDA.gb"));
  CHECK(std::string(grown.roms[grown.continueIndex].name) == "ZELDA.gb");
  // And its index really did move, so the test is not passing by accident.
  CHECK(grown.continueIndex != zelda);

  // A remembered game deleted from the card leaves no Continue row rather than
  // pointing at its neighbour.
  CHECK(!resolveContinue(grown, "GONE.gb"));
  CHECK(grown.continueIndex == -1);
  CHECK(!resolveContinue(grown, ""));
  CHECK(!resolveContinue(grown, nullptr));
  CHECK(!hasContinueRow(grown));
}

// Rows are not roms. The Continue row is a row and not a rom, and this
// conversion is the only place the two meet.
void testEveryRowOpensTheGameItNames() {
  Library lib;
  addRom(lib, "ALLEYWAY.gb", false);
  addRom(lib, "MARIO.gbc", false);
  addRom(lib, "ZELDA.gb", true);
  sortByName(lib);

  // With no Continue row, rows and roms are the same thing.
  CHECK(!hasContinueRow(lib));
  CHECK(rowCount(lib) == 3);
  for (int row = 0; row < 3; ++row) CHECK(romForRow(lib, row) == row);

  // With one, row 0 opens the remembered game and everything else shifts by one.
  CHECK(resolveContinue(lib, "ZELDA.gb"));
  CHECK(hasContinueRow(lib));
  CHECK(rowCount(lib) == 4);
  CHECK(romForRow(lib, 0) == lib.continueIndex);
  CHECK(std::string(lib.roms[romForRow(lib, 0)].name) == "ZELDA.gb");
  CHECK(romForRow(lib, 1) == 0);
  CHECK(romForRow(lib, 2) == 1);
  CHECK(romForRow(lib, 3) == 2);
  // Every row opens a real rom, and the far row is not off the end.
  for (int row = 0; row < rowCount(lib); ++row) {
    const int rom = romForRow(lib, row);
    CHECK(rom >= 0 && rom < lib.count);
  }
  // Out of range is -1, not a clamp: a clamp opens the wrong game.
  CHECK(romForRow(lib, -1) == -1);
  CHECK(romForRow(lib, rowCount(lib)) == -1);
  CHECK(romForRow(lib, 99) == -1);

  // An empty library draws nothing and opens nothing.
  Library empty;
  CHECK(rowCount(empty) == 0);
  CHECK(romForRow(empty, 0) == -1);
}

// --- the settings file -----------------------------------------------------

void testSettingsRoundTrip() {
  Settings in;
  in.layout = 1;
  in.refresh = 2;
  in.touchControls = 0;
  in.bluetoothEnabled = 1;
  in.showGameTitle = 0;
  in.sideKeysSwapped = 1;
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
  CHECK(out.sideKeysSwapped == 1);
  CHECK(out.controllerUsages == in.controllerUsages);
  // What pack writes is V5, which is what this build reads.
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

  // V4 adds the title flag and is still 18 bytes. V5's side-key byte must not
  // make an 18-byte V4 file unreadable.
  uint8_t v4[18] = {'I', 'B', 'G', 'S', 4, 0, 0, 1, 0};
  for (size_t i = 0; i < kDefaultControllerUsages.size(); ++i) v4[9 + i] = kDefaultControllerUsages[i];
  v4[17] = 0;
  Settings four;
  CHECK(unpack(v4, sizeof(v4), four));
  CHECK(four.showGameTitle == 0);
  CHECK(four.sideKeysSwapped == 0);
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

// --- turbo mode ------------------------------------------------------------
//
// PLAN.md item 6's host test: "turbo never stays active outside the game
// screen, whatever the exit path." That is the whole point of this suite, and
// it is checked against EVERY exit the plan names rather than one of them.

Turbo validatedPanel() {
  Turbo turbo;
  turbo.setPanel(true, "UC8279-68");
  return turbo;
}

void testTurboIsOffAtBootAndNeedsAValidatedPanel() {
  // A fresh Turbo is the boot state, and PLAN.md says turbo is reset at boot no
  // matter what. Nothing persists `driving`, so that is structural rather than
  // a step somebody has to remember.
  Turbo fresh;
  CHECK(!fresh.driving());
  CHECK(!fresh.enabled());
  CHECK(!fresh.acknowledged());
  CHECK(!fresh.panelSupported());
  CHECK(fresh.availability() == TurboAvailability::UnsupportedPanel);

  // On an unsupported panel nothing can turn it on, and entering the game
  // screen does not start driving.
  CHECK(fresh.toggle() == Turbo::Request::Refused);
  CHECK(!fresh.enabled());
  fresh.enterGameScreen();
  CHECK(!fresh.driving());
  // Even a confirm that should never have been raised cannot arm it.
  fresh.confirm();
  CHECK(!fresh.enabled());
  fresh.enterGameScreen();
  CHECK(!fresh.driving());
  CHECK(!fresh.needsConfirmation());

  Turbo good = validatedPanel();
  CHECK(good.panelSupported());
  CHECK(good.availability() == TurboAvailability::Available);
  CHECK(std::string(good.panelLabel()) == "UC8279-68");
  CHECK(kValidatedVariant == 0x68);
}

// The confirm dialog, which PLAN.md asks for the FIRST time turbo is turned on.
void testTheWarningIsShownOnceAndCancelCountsAsSeen() {
  Turbo turbo = validatedPanel();
  CHECK(turbo.needsConfirmation());
  CHECK(turbo.toggle() == Turbo::Request::NeedsConfirmation);
  // Asking is not enabling: until the dialog is answered turbo stays off.
  CHECK(!turbo.enabled());

  turbo.cancel();
  // Cancel leaves it off but the warning has been READ, so it is not shown
  // again.
  CHECK(!turbo.enabled());
  CHECK(turbo.acknowledged());
  CHECK(!turbo.needsConfirmation());
  // The next toggle enables straight away rather than asking twice.
  CHECK(turbo.toggle() == Turbo::Request::Enabled);
  CHECK(turbo.enabled());

  // Turning it OFF never asks.
  CHECK(turbo.toggle() == Turbo::Request::Disabled);
  CHECK(!turbo.enabled());
  CHECK(!turbo.needsConfirmation());

  // And the Enable path, from a fresh one.
  Turbo other = validatedPanel();
  CHECK(other.toggle() == Turbo::Request::NeedsConfirmation);
  other.confirm();
  CHECK(other.enabled());
  CHECK(other.acknowledged());

  // The wording is a constant, so the dialog and this test cannot disagree
  // about what the player was told.
  CHECK(std::string(kTurboWarning).find("2-3x faster") != std::string::npos);
  CHECK(std::string(kTurboWarning).find("shorten the screen's life") != std::string::npos);
  CHECK(std::string(kTurboWarning).find("games only") != std::string::npos);
}

// THE LOAD-BEARING ONE. Turbo may drive the panel on the emulator screen and
// nowhere else, out of every exit PLAN.md names.
void testTurboNeverSurvivesLeavingTheGameScreen() {
  // Each exit, applied to a turbo that IS driving, must stop it.
  using Exit = void (Turbo::*)();
  const Exit exits[] = {&Turbo::onQuit,  &Turbo::onMenuOpened, &Turbo::onSleep,        &Turbo::onLowBattery,
                        &Turbo::onCrash, &Turbo::onOtaStart,   &Turbo::leaveGameScreen};
  int covered = 0;
  for (const Exit exit : exits) {
    Turbo turbo = validatedPanel();
    turbo.confirm();
    CHECK(turbo.enabled());
    turbo.enterGameScreen();
    CHECK(turbo.driving());  // the one place it may be true
    (turbo.*exit)();
    CHECK(!turbo.driving());
    // The PREFERENCE survives the exit -- leaving a game does not forget that
    // the player wants turbo -- while the DRIVING does not.
    CHECK(turbo.enabled());
    ++covered;
  }
  // All six of PLAN.md's exits plus the generic one, so adding an alias without
  // a test cannot go unnoticed.
  CHECK(covered == 7);
}

// Turning the setting off while the game is on screen stops the panel at once:
// there is no path where the player disables turbo and it keeps driving.
void testDisablingTurboStopsDrivingImmediately() {
  Turbo turbo = validatedPanel();
  turbo.confirm();
  turbo.enterGameScreen();
  CHECK(turbo.driving());
  CHECK(turbo.toggle() == Turbo::Request::Disabled);
  CHECK(!turbo.driving());
  CHECK(!turbo.enabled());
  // Re-entering the game screen with the preference off does not start it.
  turbo.enterGameScreen();
  CHECK(!turbo.driving());
}

// A preference restored from the card cannot arm turbo on its own, and an
// enabled preference carried to an UNVALIDATED panel is dropped -- a card moved
// between two readers must not silently arm turbo on the one never validated.
void testRestoringAPreferenceDoesNotStartDriving() {
  Turbo turbo = validatedPanel();
  turbo.restore(/*enabled=*/true, /*acknowledged=*/true);
  CHECK(turbo.enabled());
  CHECK(turbo.acknowledged());
  // Restoring is not entering.
  CHECK(!turbo.driving());
  turbo.enterGameScreen();
  CHECK(turbo.driving());

  Turbo unsupported;
  unsupported.setPanel(false, "SSD1677-00");
  unsupported.restore(/*enabled=*/true, /*acknowledged=*/true);
  CHECK(!unsupported.enabled());
  unsupported.enterGameScreen();
  CHECK(!unsupported.driving());
  CHECK(unsupported.availability() == TurboAvailability::UnsupportedPanel);
  CHECK(std::string(unsupported.panelLabel()) == "SSD1677-00");
}

// Entering and leaving repeatedly must not drift: driving tracks the screen,
// not a count of transitions.
void testEnteringAndLeavingIsIdempotent() {
  Turbo turbo = validatedPanel();
  turbo.confirm();
  for (int i = 0; i < 20; ++i) {
    turbo.enterGameScreen();
    CHECK(turbo.driving());
    turbo.enterGameScreen();  // twice in a row
    CHECK(turbo.driving());
    turbo.onMenuOpened();
    CHECK(!turbo.driving());
    turbo.onMenuOpened();  // and twice out
    CHECK(!turbo.driving());
  }
  // A leave with no matching enter is harmless.
  Turbo cold = validatedPanel();
  cold.onSleep();
  CHECK(!cold.driving());
}

}  // namespace

int main() {
  testRomBankCountsFollowPeanutsTable();
  testOnlyBatteryBackedCartsAreWorthSaving();
  testTheHeaderDecidesWhetherAGameWantsColour();
  testSavePathsSitBesideTheRom();
  testTheTempAndBackupPathsHangOffTheSave();
  testAnInterruptedSaveIsLoadedFromWhatItLeft();
  testTheTwoSlotsHaveTheirOwnFiles();
  testTheSlotRecordSaysWhichIsNewer();
  testTheGameAsksOnlyWhenBothSlotsDiffer();
  testOnlyGbAndGbcFilesAreOffered();
  testTheTitleComesOffTheHeaderAndIsPrintable();

  testOnlyRomsJoinTheLibrary();
  testTheListIsAlphabeticalWhateverOrderTheCardGivesIt();
  testContinueIsResolvedByNameNotByIndex();
  testEveryRowOpensTheGameItNames();

  testSettingsRoundTrip();

  testTurboIsOffAtBootAndNeedsAValidatedPanel();
  testTheWarningIsShownOnceAndCancelCountsAsSeen();
  testTurboNeverSurvivesLeavingTheGameScreen();
  testDisablingTurboStopsDrivingImmediately();
  testRestoringAPreferenceDoesNotStartDriving();
  testEnteringAndLeavingIsIdempotent();
  testAnOlderFileStillLoads();
  testACorruptSettingsFileIsRefusedWhole();
  testTheTwoProfilesAreSeparateFiles();
  testTheRefreshFieldSurvivesForItemSix();

  std::printf("gameboy app logic: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
