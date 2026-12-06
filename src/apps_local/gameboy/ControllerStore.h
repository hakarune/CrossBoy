#pragma once

// Mappings, stored PER CONTROLLER. PLAN.md item 5 task 5.
//
// Split the way GameBoySettings.h is split, and for the same reason: `pack()`
// and `unpack()` are freestanding so the round trip and every rejection are
// host-testable, and only `load()` and `save()` touch the card. A mapping file
// that silently fails to load costs a player every button they taught the pad,
// and on the device that failure looks like nothing at all.
//
// A FILE OF ITS OWN rather than more fields in the settings file, which is a
// deliberate choice worth stating. The settings file is per colour profile --
// `game_settings.bin` and `game_settings_gbc.bin` -- because the layout a
// player wants differs between a colour game and a monochrome one. A
// controller does not: the same pad with the same buttons drives both. Putting
// mappings in the settings file would store each pad twice and let the two
// copies disagree, and teaching a pad while playing a .gb would leave it
// unmapped in a .gbc.

#include <cstddef>
#include <cstdint>

#include "ControllerMap.h"

namespace gameboy {

// A BLE address is "aa:bb:cc:dd:ee:ff", 17 characters. 18 with the terminator.
constexpr size_t kAddrBytes = 18;
// Long enough for the names pads actually advertise ("Xbox Wireless
// Controller" is 23, "Stadia Controller rev. A" is 24). Truncated rather than
// refused if a pad is wordier: a name is a label for the player, and losing its
// tail is better than losing the mapping it belongs to.
constexpr size_t kNameBytes = 32;

struct ControllerEntry {
  char addr[kAddrBytes] = {};
  char name[kNameBytes] = {};
  ControllerMap map{};

  bool used() const { return addr[0] != '\0'; }
};

// Four, to match the stack's bond count (CONFIG_BT_NIMBLE_MAX_BONDS is 4): a
// mapping for a pad the radio can no longer reconnect to is a row the player
// cannot use, so storing more entries than bonds would only ever mislead.
constexpr size_t kMaxControllers = 4;

class ControllerStore {
 public:
  // The mapping for this address, or nullptr when the pad is unknown. Const and
  // non-const, because the Controllers screen reads and the learner writes.
  const ControllerEntry* find(const char* addr) const;
  ControllerEntry* find(const char* addr);

  // Remembers `map` for this pad, replacing any mapping it had.
  //
  // False when the store is full of OTHER pads. It does not silently evict:
  // which of four controllers a player is willing to forget is their decision,
  // and the Controllers screen can say so and offer the FORGET it already has.
  bool remember(const char* addr, const char* name, const ControllerMap& map);

  // Drops this pad's mapping. True when there was one.
  bool forget(const char* addr);

  size_t count() const;
  const ControllerEntry& at(size_t index) const { return entries_[index]; }
  static constexpr size_t capacity() { return kMaxControllers; }

  // The mapping to use for a pad that has just connected: its stored one if it
  // has one, otherwise the built-in default for its name. `stored` says which,
  // so the screen can show "LEARNED" against a pad the player taught rather
  // than presenting a guess as their own choice.
  ControllerMap mapFor(const char* addr, const char* name, bool* stored = nullptr) const;

  // --- the file ------------------------------------------------------------
  //
  // Fixed-size records, because a mapping is eight bytes and a variable-length
  // format would be more code than the thing it stores.
  static constexpr uint8_t kFormatVersion = 1;
  static constexpr size_t kRecordBytes = kAddrBytes + kNameBytes + kGbInputs;  // 58
  static constexpr size_t kHeaderBytes = 6;                                     // magic(4) + version + count
  static constexpr size_t kFileBytes = kHeaderBytes + kMaxControllers * kRecordBytes;

  // Reads a file into `out`. False and `out` untouched when the buffer is not a
  // controller file this build understands, which leaves the caller with an
  // empty store -- every pad then falls back to its built-in default, which is
  // playable. That is the whole fallback and it is why a corrupt file is not an
  // error the player has to understand.
  static bool unpack(const uint8_t* bytes, size_t count, ControllerStore& out);
  // Writes the store. `bytes` must hold kFileBytes.
  void pack(uint8_t* bytes) const;

  static const char* path() { return "/.crosspoint/game_controllers.bin"; }
  static const char* tempPath() { return "/.crosspoint/game_controllers.tmp"; }

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Both leave the store alone and answer false on any failure.
  bool load();
  bool save() const;
#endif

 private:
  ControllerEntry entries_[kMaxControllers]{};
};

}  // namespace gameboy
