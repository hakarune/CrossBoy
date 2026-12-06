#pragma once

// Which gamepad button is the Game Boy's A -- and the input merge that lets a
// pad, a finger and the two side keys all drive the same game at once.
//
// Freestanding. No NimBLE, no renderer, no storage: a mapping is numbers, a
// report is numbers, and the merge is boolean algebra, so all three are
// host-testable (host-tests/gameboy) against descriptor bytes rather than
// against a controller nobody has on the desk.
//
// The split that matters here is between the DESCRIPTOR's job and this file's.
// `freeink::parseGamepadReportMap` already answered "where in the report are
// the buttons", which is the pad's own business and is not negotiable. This
// answers "which of those buttons does the player want to be A", which is the
// player's business and is a preference. Keeping them apart is what lets a pad
// nobody has ever seen work with a mapping the player makes in thirty seconds.

#include <cstddef>
#include <cstdint>

#include "HidGamepad.h"

namespace gameboy {

// The Game Boy's eight inputs, in the order a mapping stores them. Deliberately
// the SAME order as Settings::controllerUsages (Up, Down, Left, Right, A, B,
// Start, Select) so the keyboard table and the gamepad table read alike and a
// reader of one is not surprised by the other.
//
// NOT named GbButton, which it was at first. MappedInputManager's own `Button`
// enum is the READER's hardware keys, and host-tests/docsclaims censuses those
// by grepping src/apps_local for that enum's scoped names -- a grep a `GbButton`
// matched on its tail, making this app look as though it read the device's page
// keys. The tool was right to complain: these are the emulated handheld's
// inputs and have nothing to do with the reader's keys, and a name that
// conflates the two misleads a person as readily as it misled the grep.
enum class GbInput : uint8_t { Up = 0, Down, Left, Right, A, B, Start, Select };
constexpr size_t kGbInputs = 8;

// Nothing is mapped to this input.
//
// For the four directions that is the ORDINARY state, not a gap: the hat and
// the left stick drive the D-pad, as PLAN.md asks, and a pad whose D-pad is a
// hat has no buttons to map there. For A, B, Start and Select it means the
// player has not said yet.
constexpr uint8_t kUnmapped = 0xFF;

// A gamepad button, as a bit index into GamepadState::buttons. Bit n is the
// button the descriptor numbered n+1, so this is one less than the number a
// controller's documentation prints -- which is exactly the sort of off-by-one
// worth stating once here rather than rediscovering in a mapping that is wrong
// by one button.
struct ControllerMap {
  uint8_t button[kGbInputs] = {kUnmapped, kUnmapped, kUnmapped, kUnmapped, kUnmapped, kUnmapped, kUnmapped, kUnmapped};

  constexpr uint8_t at(const GbInput b) const { return button[static_cast<size_t>(b)]; }
  constexpr void set(const GbInput b, const uint8_t bit) { button[static_cast<size_t>(b)] = bit; }
  constexpr bool mapped(const GbInput b) const { return at(b) != kUnmapped; }
  // The four a player cannot play without. The directions are not in it,
  // because a hat covers them.
  constexpr bool playable() const {
    return mapped(GbInput::A) && mapped(GbInput::B) && mapped(GbInput::Start) && mapped(GbInput::Select);
  }
};

// --- Built-in defaults -----------------------------------------------------
//
// PROVENANCE, stated plainly because it decides how much to trust these: the
// button indices below are CONSTRUCTED from public descriptions of the two
// layouts, the same standing as `descriptors/stadia_shaped.h`. Nobody has held
// either pad against this code. CHECKPOINT 3a captures a real Stadia's report
// map, and the honest expectation is that one of these tables then changes.
//
// They are a convenience, not a dependency. The learner below is what actually
// makes a pad work, and it asks the player to press the buttons, which is right
// whatever the defaults say. A default that is wrong costs a player one trip
// through the learner; a default that is missing costs them the same trip. So
// these are worth having and not worth trusting.
struct NamedDefaults {
  // Matched as a case-insensitive substring of the advertised name.
  const char* match;
  const char* label;
  ControllerMap map;
};

// Xbox wireless controller over BLE. Standard HID gamepad: A and B are buttons
// 1 and 2, View and Menu the two small centre buttons. Start is Menu and Select
// is View, which is where every emulator puts them.
constexpr uint8_t kXboxA = 0;      // button 1
constexpr uint8_t kXboxB = 1;      // button 2
constexpr uint8_t kXboxView = 10;  // button 11
constexpr uint8_t kXboxMenu = 11;  // button 12

// Stadia controller. A/B/X/Y are buttons 1-4, and the two centre buttons are
// Options and Menu.
constexpr uint8_t kStadiaA = 0;        // button 1
constexpr uint8_t kStadiaB = 1;        // button 2
constexpr uint8_t kStadiaOptions = 8;  // button 9
constexpr uint8_t kStadiaMenu = 9;     // button 10

// The Game Boy's A is on the RIGHT and its B on the left, which is the
// opposite hand order from an Xbox pad's A (bottom) and B (right). Mapping GB A
// to the pad's A and GB B to the pad's B keeps the LABELS matching, and that is
// what a player reads. Anyone who wants the positions to match instead has the
// learner.
constexpr ControllerMap xboxMap() {
  ControllerMap m{};
  m.set(GbInput::A, kXboxA);
  m.set(GbInput::B, kXboxB);
  m.set(GbInput::Start, kXboxMenu);
  m.set(GbInput::Select, kXboxView);
  return m;
}

constexpr ControllerMap stadiaMap() {
  ControllerMap m{};
  m.set(GbInput::A, kStadiaA);
  m.set(GbInput::B, kStadiaB);
  m.set(GbInput::Start, kStadiaMenu);
  m.set(GbInput::Select, kStadiaOptions);
  return m;
}

// Any pad at all: the first four buttons the descriptor declared. Wrong as
// often as not, and still better than an empty mapping, because it gets a
// player into a game and the learner fixes it from there.
constexpr ControllerMap genericMap() {
  ControllerMap m{};
  m.set(GbInput::A, 0);
  m.set(GbInput::B, 1);
  m.set(GbInput::Start, 3);
  m.set(GbInput::Select, 2);
  return m;
}

// The default for a pad with this advertised name. Never fails: an unknown name
// gets genericMap(). `label` says which table was chosen, so the Controllers
// screen can show the player what it guessed rather than presenting a guess as
// a fact.
ControllerMap defaultMapFor(const char* name, const char** label = nullptr);

// --- The learner -----------------------------------------------------------
//
// "Press the button for A", and so on. PLAN.md task 5.
//
// A state machine rather than a loop with a callback, because it has to be
// driven one report at a time from the activity's loop and must be
// host-testable without a radio.
class MapLearner {
 public:
  // `withDirections` asks for the four directions as well. Pass it for a pad
  // whose descriptor declared neither a hat nor axes -- there is then nothing
  // to drive the D-pad and the directions must be buttons.
  void start(bool withDirections);
  bool running() const { return running_; }
  bool done() const { return !running_ && finished_; }
  // Which input is being asked for now. Only meaningful while running().
  GbInput asking() const { return asking_; }

  // One report's button mask. Returns true when this report assigned something,
  // which is the activity's cue to repaint.
  //
  // Assigns on a RISING edge only, and only for a bit not already used by this
  // mapping. Both matter: without the edge, one held button fills every
  // remaining input in four consecutive reports; without the used-bit check, a
  // player who presses the same button twice maps it twice and loses an input
  // with no sign that anything went wrong.
  bool offer(uint16_t buttons);

  // The player skips this input: it stays unmapped and the learner moves on.
  // Select is the one a Game Boy player can most often live without.
  void skip();
  void cancel();

  const ControllerMap& result() const { return map_; }

 private:
  void advance();

  ControllerMap map_{};
  GbInput asking_ = GbInput::A;
  uint16_t lastButtons_ = 0;
  bool running_ = false;
  bool finished_ = false;
  bool withDirections_ = false;
  // Whether the previous report is known. Cleared by start() ONLY: the first
  // report of a session is a baseline, never an answer, because a player who
  // opened the learner by tapping the pad's A is still holding it when that
  // report arrives.
  //
  // Deliberately NOT cleared per question -- see advance(). The rising-edge
  // rule already stops a held button answering twice, and re-baselining would
  // swallow a press that arrives in the same report as the previous release.
  bool haveBaseline_ = false;
};

// --- The merge -------------------------------------------------------------

// The Game Boy's pad, as the emulator wants it.
struct GbPad {
  bool up = false;
  bool down = false;
  bool left = false;
  bool right = false;
  bool a = false;
  bool b = false;
  bool start = false;
  bool select = false;

  bool any() const { return up || down || left || right || a || b || start || select; }
};

// One gamepad report through one mapping. The D-pad comes from the hat and the
// left stick (freeink::directionsFrom, which is the SDK's merge of those two),
// and from mapped direction buttons as well -- a pad can have both, and holding
// either should work.
GbPad fromGamepad(const ControllerMap& map, const freeink::GamepadState& state, int16_t deadzone);

// Everything at once: PLAN.md task 6. A player may hold B with a side key while
// a finger is on the touch D-pad and a controller sits on the table, and all
// three have to work.
//
// The merge is OR, which is the only answer that does not need a notion of
// which input device is "in charge" -- and that notion is exactly what makes
// multi-device input feel broken, because the moment a player touches the
// screen their controller stops working.
GbPad merge(const GbPad& a, const GbPad& b);

}  // namespace gameboy
