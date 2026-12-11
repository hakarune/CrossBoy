#pragma once

// What a Game Boy cartridge header says, and where its save file goes.
// Freestanding: no storage, no renderer, no emulator core.
//
// Lifted out of Ink-boy's GameBoyActivity so it can be host-tested. Every
// function here decides something a corrupt or unexpected ROM could get wrong,
// and on the device each failure is quiet: a wrong bank count reads the wrong
// number of bytes off the card, a wrong save path writes somebody else's save,
// and a cartridge wrongly called battery-backed saves a file no game will read.

#include <cstddef>
#include <cstdint>

namespace gameboy {

// The Game Boy header occupies the first 0x150 bytes, so a file shorter than
// that is not a cartridge whatever its extension says.
constexpr size_t kRomHeaderSize = 0x150;
constexpr size_t kRomBankBytes = 0x4000;

// Header offsets, named rather than spelled at the use site.
constexpr size_t kHeaderCgbFlag = 0x143;
constexpr size_t kHeaderCartType = 0x147;
constexpr size_t kHeaderRomSizeCode = 0x148;

// The longest path the activity will build. Ink-boy's bound, kept: the three
// save paths are all derived from the ROM path and a card can nest deeply.
constexpr size_t kMaxPathLength = 512;

// How many 16KB banks a ROM-size code means, or 0 when the code is one this
// build cannot serve.
//
// Peanut-GB's own table covers codes 0 to 8, so anything above that is refused
// rather than guessed: the count decides how many bytes are read off the card,
// and a guess too large reads past the file while one too small silently
// truncates the game.
constexpr size_t romBankCountFromCode(const uint8_t code) {
  if (code > 8) return 0;
  return static_cast<size_t>(2) << code;
}

// The ROM size a header claims, or 0 when the code is unsupported.
constexpr size_t romSizeFromCode(const uint8_t code) { return romBankCountFromCode(code) * kRomBankBytes; }

// Whether a cartridge type keeps battery-backed RAM, which is the only kind
// whose contents are worth writing to a .sav. Saving one that is not would
// leave a file no game ever reads; not saving one that is loses the player's
// progress.
//
// Ink-boy's list, unchanged. MBC7 (0x1E) is included even though Peanut-GB
// rejects the cartridge, because this answers what the HEADER says and the
// core's refusal is a separate question.
constexpr bool isBatteryBackedCart(const uint8_t type) {
  switch (type) {
    case 0x03:  // MBC1 + RAM + BATTERY
    case 0x06:  // MBC2 + BATTERY
    case 0x09:  // ROM + RAM + BATTERY
    case 0x0F:  // MBC3 + TIMER + BATTERY
    case 0x10:  // MBC3 + TIMER + RAM + BATTERY
    case 0x13:  // MBC3 + RAM + BATTERY
    case 0x1B:  // MBC5 + RAM + BATTERY
    case 0x1E:  // MBC7 + RAM + BATTERY
      return true;
    default:
      return false;
  }
}

// Whether the header says the game wants the Color hardware.
//
// Bit 7 of 0x143, which is what catches a CGB game saved with a .gb extension:
// the extension is the player's filename and this is the cartridge's own
// answer, so the core is chosen from this rather than from the name.
constexpr bool headerWantsColour(const uint8_t cgbFlag) { return (cgbFlag & 0x80U) != 0; }

// The .sav path for a ROM path, written into `out` (which must hold
// kMaxPathLength bytes). Returns false and writes an empty string when the
// result would not fit or the input is unusable.
//
// The extension is replaced only when there is one AFTER the last '/': a
// directory with a dot in its name and a file with none (`/Games/v1.0/MARIO`)
// must not have its directory truncated, which is what a naive
// `find_last_of('.')` does. Ink-boy guards the same case; this is that guard
// with the bound checked rather than asserted afterwards.
bool saveFilePathFor(const char* romPath, char* out, size_t outSize);

// `<save>.tmp` and `<save>.bak`, the two paths the save sequence needs. Same
// contract as above.
bool tempSavePathFor(const char* savePath, char* out, size_t outSize);
bool backupSavePathFor(const char* savePath, char* out, size_t outSize);
// The AUTO-SAVE slot beside the SAVE (`ZELDA.sav` -> `ZELDA.auto.sav`), and the
// record of which slot is newer (`ZELDA.sav.slots`). GameBoySaveSlots.h says
// why there are two. Same contract as above.
bool autoSavePathFor(const char* savePath, char* out, size_t outSize);
bool slotRecordPathFor(const char* savePath, char* out, size_t outSize);

// Which file holds the player's save at load time.
//
// The save sequence is: write the temp in full, rename the save to the backup,
// rename the temp to the save, remove the backup. Power can fail between any
// two steps, and the file to load follows from what is left:
//  - the save exists: it is the newest complete copy (a leftover backup or temp
//    is older, or a temp write that never finished).
//  - no save but a complete temp: the temp was written in full before anything
//    was renamed, so it is newer than any backup. This is also a first save
//    interrupted before its one rename.
//  - no save, no complete temp, a backup: the previous save, staged and never
//    replaced.
//  - none of them: a game never saved, the only case that starts from zeros.
// Treating a missing save as a new game in the second and third cases loads
// zeros, and the next two saves then delete the backup that held the game.
enum class SaveSource : uint8_t { None, Main, Temp, Backup };
constexpr SaveSource saveSourceFor(const bool saveExists, const bool tempComplete, const bool backupExists) {
  if (saveExists) return SaveSource::Main;
  if (tempComplete) return SaveSource::Temp;
  if (backupExists) return SaveSource::Backup;
  return SaveSource::None;
}

// Whether a filename is a ROM this app will offer, case-insensitively: `.gb` or
// `.gbc` and nothing else. A card holds box art, readmes and save files beside
// the games.
bool isRomFilename(const char* name);
// Whether a filename is `.gbc` specifically, which is the extension half of the
// core choice; `headerWantsColour` is the other half and wins.
bool isColourRomFilename(const char* name);

// The game's display title from the header's 16-byte name field, written into
// `out` (17 bytes or more), trimmed of padding. Returns false when the field
// holds nothing printable, which is when the caller falls back to a generic
// name rather than drawing control characters into a header band.
bool romTitleFromHeader(const uint8_t* header, size_t headerSize, char* out, size_t outSize);

}  // namespace gameboy
