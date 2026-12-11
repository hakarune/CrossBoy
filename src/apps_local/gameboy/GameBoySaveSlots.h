#pragma once

// The two save slots a battery-backed game keeps, and the small record that
// says which one is newer. Freestanding: no storage, no clock, no logging.
//
// SAVE is the player's own: written when they pick SAVE in the menu, when they
// quit and when the reader sleeps. It is `<game>.sav`, the file every other
// Game Boy emulator reads, so a card moved to another device keeps the game.
// AUTO-SAVE is written by the timer while the game runs and by the emergency
// save when a core crashes, into `<game>.auto.sav`. Because neither timer nor
// crash ever touches SAVE, a bad moment the player did not choose cannot
// replace the save they did.
//
// Which slot is newer cannot come from the card's file dates: the reader's
// clock may never have been set, and then every file carries the same default
// date. So each write stamps a sequence number (and the wall clock, shown only
// when it looks real) into `<game>.sav.slots`.

#include <cstddef>
#include <cstdint>

namespace gameboy {

enum class SaveSlot : uint8_t { Save = 0, Auto = 1 };
constexpr size_t kSaveSlotCount = 2;
constexpr size_t slotIndex(const SaveSlot slot) { return static_cast<size_t>(slot); }

struct SlotStamp {
  // 0 = never written by a build that keeps this record.
  uint32_t seq = 0;
  // Unix seconds from the device clock at the write; may be meaningless.
  uint32_t time = 0;
};

struct SlotRecord {
  SlotStamp slot[kSaveSlotCount];
};

// "GBSL", version, then seq and time for SAVE and then for AUTO-SAVE, each a
// little-endian uint32.
constexpr uint8_t kSlotRecordVersion = 1;
constexpr size_t kSlotRecordBytes = 5 + kSaveSlotCount * 8;

inline void putU32(uint8_t* at, const uint32_t v) {
  at[0] = static_cast<uint8_t>(v);
  at[1] = static_cast<uint8_t>(v >> 8);
  at[2] = static_cast<uint8_t>(v >> 16);
  at[3] = static_cast<uint8_t>(v >> 24);
}
inline uint32_t getU32(const uint8_t* at) {
  return static_cast<uint32_t>(at[0]) | (static_cast<uint32_t>(at[1]) << 8) | (static_cast<uint32_t>(at[2]) << 16) |
         (static_cast<uint32_t>(at[3]) << 24);
}

// `bytes` must hold kSlotRecordBytes.
inline void packSlotRecord(const SlotRecord& record, uint8_t* bytes) {
  bytes[0] = 'G';
  bytes[1] = 'B';
  bytes[2] = 'S';
  bytes[3] = 'L';
  bytes[4] = kSlotRecordVersion;
  for (size_t i = 0; i < kSaveSlotCount; ++i) {
    putU32(bytes + 5 + i * 8, record.slot[i].seq);
    putU32(bytes + 9 + i * 8, record.slot[i].time);
  }
}

// A record that is short, mislabelled or from a newer version is refused
// whole and `out` is left untouched; the caller then treats both slots as
// unstamped, which only costs the "newer" hint, never a save.
inline bool unpackSlotRecord(const uint8_t* bytes, const size_t count, SlotRecord& out) {
  if (bytes == nullptr || count < kSlotRecordBytes) return false;
  if (bytes[0] != 'G' || bytes[1] != 'B' || bytes[2] != 'S' || bytes[3] != 'L') return false;
  if (bytes[4] != kSlotRecordVersion) return false;
  SlotRecord parsed;
  for (size_t i = 0; i < kSaveSlotCount; ++i) {
    parsed.slot[i].seq = getU32(bytes + 5 + i * 8);
    parsed.slot[i].time = getU32(bytes + 9 + i * 8);
  }
  out = parsed;
  return true;
}

// A write to `slot` makes it the newest: one past the highest stamp either
// slot holds.
inline void stampSlot(SlotRecord& record, const SaveSlot slot, const uint32_t now) {
  uint32_t highest = 0;
  for (const auto& s : record.slot) highest = s.seq > highest ? s.seq : highest;
  record.slot[slotIndex(slot)].seq = highest + 1;
  record.slot[slotIndex(slot)].time = now;
}

// The slot written last. A tie, or a card with no record (saves from before
// slots existed), answers SAVE: the one the player made on purpose.
inline SaveSlot newerSlot(const SlotRecord& record) {
  return record.slot[slotIndex(SaveSlot::Auto)].seq > record.slot[slotIndex(SaveSlot::Save)].seq ? SaveSlot::Auto
                                                                                                    : SaveSlot::Save;
}

// 2024-01-01. A reader whose clock was never set reports 1970 or 2000, and a
// time like that shown on the picker would be a lie, so it is left off.
constexpr uint32_t kPlausibleSaveTime = 1704067200U;
constexpr bool saveTimeIsPlausible(const uint32_t unixSeconds) { return unixSeconds >= kPlausibleSaveTime; }

// What starting a game does with its slots. `saveFound` / `autoFound` mean the
// slot resolved to a file (its own, or one recovered from an interrupted
// write); `same` that both hold identical bytes.
enum class SlotPlan : uint8_t { NewGame, LoadSave, LoadAuto, Ask };
constexpr SlotPlan slotPlanFor(const bool saveFound, const bool autoFound, const bool same) {
  if (saveFound && autoFound) return same ? SlotPlan::LoadSave : SlotPlan::Ask;
  if (saveFound) return SlotPlan::LoadSave;
  if (autoFound) return SlotPlan::LoadAuto;
  return SlotPlan::NewGame;
}

}  // namespace gameboy
