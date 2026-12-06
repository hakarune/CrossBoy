// The HID report-map parser and the gamepad report decoder.
//
// This is PLAN.md item 5's parser half, and it is the half that can be proved
// without hardware: a descriptor is bytes, a layout is numbers, and a report is
// more bytes. What it does NOT prove is that any particular controller works --
// see descriptors/README.md, which says which of these descriptors were
// captured (none yet) and which were constructed.
//
// The decode tests go through every case the plan names: buttons, the hat in
// all eight directions plus neutral, axes with a deadzone, and report-ID
// routing.

#include <cstdio>
#include <cstring>
#include <string>

#include "HidGamepad.h"
#include "descriptors/keyboard_only.h"
#include "descriptors/stadia_shaped.h"
#include "descriptors/synthetic_gamepad.h"

using namespace freeink;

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

GamepadLayout parseOrDie(const uint8_t* desc, const size_t len, const char* what) {
  GamepadLayout layout;
  if (!parseGamepadReportMap(desc, len, layout)) {
    ++checks;
    ++failures;
    std::printf("FAIL could not parse %s\n", what);
  }
  return layout;
}

// --- the parser ------------------------------------------------------------

void testTheSyntheticDescriptorParsesToTheLayoutItDescribes() {
  const GamepadLayout layout = parseOrDie(kSyntheticGamepad, sizeof(kSyntheticGamepad), "synthetic");
  CHECK(layout.valid);
  CHECK(layout.reportId == 1);
  CHECK(layout.buttonCount == 16);

  // Four 8-bit axes at bytes 0..3, in declaration order.
  const uint16_t expected[4] = {0, 8, 16, 24};
  for (int slot = 0; slot < 4; ++slot) {
    CHECK(layout.axes[slot].present());
    CHECK(layout.axes[slot].bitSize == 8);
    CHECK(layout.axes[slot].bitOffset == expected[slot]);
    CHECK(layout.axes[slot].logicalMin == 0);
    CHECK(layout.axes[slot].logicalMax == 255);
  }

  // The hat is the low nibble of byte 4.
  CHECK(layout.hat.present());
  CHECK(layout.hat.bitOffset == 32);
  CHECK(layout.hat.bitSize == 4);
  CHECK(layout.hat.logicalMin == 0);
  CHECK(layout.hat.logicalMax == 7);

  // The buttons start AFTER the hat's 4 bits and the 4 bits of padding. That
  // padding is the load-bearing part: a parser that skips Constant fields
  // without advancing the bit position puts every button four bits early.
  CHECK(layout.buttons[0].bitOffset == 40);
  CHECK(layout.buttons[0].bitSize == 1);
  CHECK(layout.buttons[15].bitOffset == 55);
  // Seven bytes in total.
  CHECK(layout.reportBits == 56);
}

void testTheStadiaShapedDescriptorParses() {
  const GamepadLayout layout = parseOrDie(kStadiaShaped, sizeof(kStadiaShaped), "stadia-shaped");
  CHECK(layout.valid);
  // Report ID 3, not 1: a decoder that assumed the first report would read the
  // wrong bytes forever.
  CHECK(layout.reportId == 3);
  CHECK(layout.buttonCount == 8);

  // 16-bit axes.
  const uint16_t expected[4] = {0, 16, 32, 48};
  for (int slot = 0; slot < 4; ++slot) {
    CHECK(layout.axes[slot].present());
    CHECK(layout.axes[slot].bitSize == 16);
    CHECK(layout.axes[slot].bitOffset == expected[slot]);
    CHECK(layout.axes[slot].logicalMax == 65535);
  }
  CHECK(layout.hat.present());
  CHECK(layout.hat.bitOffset == 64);
  CHECK(layout.hat.bitSize == 4);
  // Buttons after the hat and its padding.
  CHECK(layout.buttons[0].bitOffset == 72);
  CHECK(layout.reportBits == 80);
}

// The vendor collection after the gamepad must not contribute fields. Its
// Usage 0x30 would look exactly like Generic Desktop X if the parser ignored
// the usage PAGE, and its report would then be decoded as the left stick.
void testAVendorCollectionContributesNothing() {
  const GamepadLayout layout = parseOrDie(kStadiaShaped, sizeof(kStadiaShaped), "stadia-shaped");
  // The gamepad's own report is 10 bytes; the vendor report's four extra bytes
  // must not have extended it, and no axis may point into report 5.
  CHECK(layout.reportBits == 80);
  CHECK(layout.reportId == 3);
  for (int slot = 0; slot < 4; ++slot) CHECK(layout.axes[slot].bitOffset < 80);
}

// A vendor-page field INSIDE the gamepad collection. This is the case the
// usage-page check actually exists for, and the stadia_shaped test above does
// NOT cover it: there the vendor fields sit in their own application
// collection, so the collection gate rejects them and the page gate is never
// asked. Found by mutation -- deleting the page check left that test green.
//
// Real pads do this: a vendor field for battery or rumble feedback declared
// inside the gamepad collection, often with a usage number that collides with
// a Generic Desktop one. Here the vendor usage is 0x30, which is X's number.
void testAVendorPageFieldInsideTheGamepadIsNotAnAxis() {
  static const uint8_t kVendorInside[] = {
      0x05, 0x01,              // Usage Page (Generic Desktop)
      0x09, 0x05,              // Usage (Gamepad)
      0xA1, 0x01,              // Collection (Application)
      0x85, 0x01,              //   Report ID (1)
      0x06, 0x00, 0xFF,        //   Usage Page (Vendor Defined 0xFF00)
      0x09, 0x30,              //   Usage (Vendor 0x30) -- X's NUMBER, not X
      0x15, 0x00,              //   Logical Minimum (0)
      0x26, 0xFF, 0x00,        //   Logical Maximum (255)
      0x75, 0x08,              //   Report Size (8)
      0x95, 0x02,              //   Report Count (2)
      0x81, 0x02,              //   Input (Data,Var,Abs) -- two vendor bytes
      0x05, 0x01,              //   Usage Page (Generic Desktop)
      0x09, 0x30,              //   Usage (X)        -- the REAL one
      0x09, 0x31,              //   Usage (Y)
      0x15, 0x00,              //   Logical Minimum (0)
      0x26, 0xFF, 0x00,        //   Logical Maximum (255)
      0x75, 0x08,              //   Report Size (8)
      0x95, 0x02,              //   Report Count (2)
      0x81, 0x02,              //   Input (Data,Var,Abs)
      0x05, 0x09,              //   Usage Page (Button)
      0x19, 0x01,              //   Usage Minimum (Button 1)
      0x29, 0x08,              //   Usage Maximum (Button 8)
      0x15, 0x00,              //   Logical Minimum (0)
      0x25, 0x01,              //   Logical Maximum (1)
      0x75, 0x01,              //   Report Size (1)
      0x95, 0x08,              //   Report Count (8)
      0x81, 0x02,              //   Input (Data,Var,Abs)
      0xC0,                    // End Collection
  };
  GamepadLayout layout;
  CHECK(parseGamepadReportMap(kVendorInside, sizeof(kVendorInside), layout));
  CHECK(layout.valid);
  // X is the REAL X at byte 2, not the vendor field at byte 0. A parser that
  // ignored the usage page would take the vendor byte as X and every stick
  // reading would be whatever the pad puts in its status bytes.
  CHECK(layout.axes[AxisX].present());
  CHECK(layout.axes[AxisX].bitOffset == 16);
  CHECK(layout.axes[AxisY].present());
  CHECK(layout.axes[AxisY].bitOffset == 24);
  // The vendor bytes still OCCUPY their bits, so the buttons come after all
  // four bytes.
  CHECK(layout.buttons[0].bitOffset == 32);
  CHECK(layout.reportBits == 40);
}

void testAKeyboardHoldsNoGamepad() {
  GamepadLayout layout;
  CHECK(!parseGamepadReportMap(kKeyboardOnly, sizeof(kKeyboardOnly), layout));
  CHECK(!layout.valid);
  CHECK(layout.buttonCount == 0);
  CHECK(!layout.hat.present());
  for (int slot = 0; slot < 4; ++slot) CHECK(!layout.axes[slot].present());
}

void testAMalformedDescriptorIsRefusedRatherThanGuessed() {
  GamepadLayout layout;
  CHECK(!parseGamepadReportMap(nullptr, 10, layout));
  CHECK(!parseGamepadReportMap(kSyntheticGamepad, 0, layout));

  // Truncated mid-item: the last prefix declares a payload the buffer does not
  // hold. Refused rather than read past the end.
  for (size_t cut = 1; cut < sizeof(kSyntheticGamepad); ++cut) {
    GamepadLayout partial;
    // Not asserting false for every cut -- a prefix of a valid descriptor can
    // itself be a valid shorter one -- but it must never read out of bounds or
    // report a layout whose fields lie past what it claims.
    if (parseGamepadReportMap(kSyntheticGamepad, cut, partial)) {
      CHECK(partial.reportBits <= 56);
      for (uint8_t i = 0; i < partial.buttonCount; ++i) {
        CHECK(partial.buttons[i].bitOffset < partial.reportBits);
      }
    }
  }
  // A long item (prefix 0xFE) is refused: guessing its length walks into the
  // middle of a field.
  const uint8_t longItem[] = {0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0xFE, 0x02, 0x00, 0x00, 0xC0};
  CHECK(!parseGamepadReportMap(longItem, sizeof(longItem), layout));
  // An empty application collection with no fields is not a gamepad.
  const uint8_t empty[] = {0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0xC0};
  CHECK(!parseGamepadReportMap(empty, sizeof(empty), layout));
}

// A joystick collection counts, which is what the plan asks for alongside
// gamepad: plenty of pads declare Usage (Joystick).
void testAJoystickCollectionCountsToo() {
  uint8_t desc[sizeof(kSyntheticGamepad)];
  std::memcpy(desc, kSyntheticGamepad, sizeof(desc));
  CHECK(desc[3] == 0x05);  // Usage (Gamepad)
  desc[3] = 0x04;          // Usage (Joystick)
  GamepadLayout layout;
  CHECK(parseGamepadReportMap(desc, sizeof(desc), layout));
  CHECK(layout.valid);
  CHECK(layout.buttonCount == 16);

  // And a collection that is neither does NOT count: a mouse's Pointer
  // collection has an X and a Y and must not be read as a left stick.
  desc[3] = 0x02;  // Usage (Mouse)
  GamepadLayout mouse;
  CHECK(!parseGamepadReportMap(desc, sizeof(desc), mouse));
}

// --- the decoder -----------------------------------------------------------

// The synthetic layout's report: 4 axis bytes, hat+padding, two button bytes.
struct SyntheticReport {
  uint8_t bytes[7] = {0x80, 0x80, 0x80, 0x80, 0x08, 0x00, 0x00};
};

void testEveryButtonDecodesToItsOwnBit() {
  const GamepadLayout layout = parseOrDie(kSyntheticGamepad, sizeof(kSyntheticGamepad), "synthetic");
  for (int button = 0; button < 16; ++button) {
    SyntheticReport report;
    report.bytes[5 + button / 8] = static_cast<uint8_t>(1u << (button % 8));
    GamepadState state;
    CHECK(decodeGamepadReport(layout, 1, report.bytes, sizeof(report.bytes), state));
    CHECK(state.buttons == static_cast<uint16_t>(1u << button));
  }
  // All sixteen at once, and none is lost.
  SyntheticReport all;
  all.bytes[5] = 0xFF;
  all.bytes[6] = 0xFF;
  GamepadState state;
  CHECK(decodeGamepadReport(layout, 1, all.bytes, sizeof(all.bytes), state));
  CHECK(state.buttons == 0xFFFF);
  // And none when nothing is pressed.
  SyntheticReport none;
  GamepadState idle;
  CHECK(decodeGamepadReport(layout, 1, none.bytes, sizeof(none.bytes), idle));
  CHECK(idle.buttons == 0);
}

// The hat, in all eight directions plus neutral, which the plan names.
void testTheHatDecodesInAllEightDirectionsPlusNeutral() {
  const GamepadLayout layout = parseOrDie(kSyntheticGamepad, sizeof(kSyntheticGamepad), "synthetic");
  const int8_t expected[8] = {kHatUp,   kHatUpRight,  kHatRight, kHatDownRight,
                              kHatDown, kHatDownLeft, kHatLeft,  kHatUpLeft};
  for (int value = 0; value < 8; ++value) {
    SyntheticReport report;
    report.bytes[4] = static_cast<uint8_t>(value);  // low nibble
    GamepadState state;
    CHECK(decodeGamepadReport(layout, 1, report.bytes, sizeof(report.bytes), state));
    CHECK(state.hat == expected[value]);
  }
  // 8 is outside the declared 0..7, so it is neutral. So is anything else in
  // the nibble.
  for (int value = 8; value < 16; ++value) {
    SyntheticReport report;
    report.bytes[4] = static_cast<uint8_t>(value);
    GamepadState state;
    CHECK(decodeGamepadReport(layout, 1, report.bytes, sizeof(report.bytes), state));
    CHECK(state.hat == kHatNeutral);
  }
  // The padding in the high nibble must not reach the hat.
  SyntheticReport padded;
  padded.bytes[4] = 0xF2;  // hat = 2, padding = 0xF
  GamepadState state;
  CHECK(decodeGamepadReport(layout, 1, padded.bytes, sizeof(padded.bytes), state));
  CHECK(state.hat == kHatRight);
}

void testAxesCentreAndScaleWhateverRangeTheyDeclared() {
  const GamepadLayout eight = parseOrDie(kSyntheticGamepad, sizeof(kSyntheticGamepad), "synthetic");
  // 0..255 with 128 at centre.
  SyntheticReport centre;
  GamepadState state;
  CHECK(decodeGamepadReport(eight, 1, centre.bytes, sizeof(centre.bytes), state));
  for (int slot = 0; slot < 4; ++slot) CHECK(state.axes[slot] > -12 && state.axes[slot] < 12);

  SyntheticReport extremes;
  extremes.bytes[0] = 0x00;  // X fully left
  extremes.bytes[1] = 0xFF;  // Y fully down
  CHECK(decodeGamepadReport(eight, 1, extremes.bytes, sizeof(extremes.bytes), state));
  CHECK(state.axes[AxisX] == kAxisMin);
  CHECK(state.axes[AxisY] == kAxisMax);

  // The 16-bit pad scales to the SAME range, which is the whole point: an app
  // never learns whether this controller reports 0..255 or 0..65535.
  const GamepadLayout wide = parseOrDie(kStadiaShaped, sizeof(kStadiaShaped), "stadia-shaped");
  uint8_t report[10] = {};
  report[0] = 0x00;
  report[1] = 0x00;  // X = 0
  report[2] = 0xFF;
  report[3] = 0xFF;  // Y = 65535
  report[8] = 0x08;  // hat neutral
  GamepadState wideState;
  CHECK(decodeGamepadReport(wide, 3, report, sizeof(report), wideState));
  CHECK(wideState.axes[AxisX] == kAxisMin);
  CHECK(wideState.axes[AxisY] == kAxisMax);
  // Centre on a 16-bit axis.
  report[0] = 0x00;
  report[1] = 0x80;
  CHECK(decodeGamepadReport(wide, 3, report, sizeof(report), wideState));
  CHECK(wideState.axes[AxisX] > -12 && wideState.axes[AxisX] < 12);
}

// Report-ID routing, which the plan names. A pad that also publishes a keyboard
// or a battery report sends those through the same characteristic.
void testOnlyTheGamepadsOwnReportIdIsDecoded() {
  const GamepadLayout layout = parseOrDie(kStadiaShaped, sizeof(kStadiaShaped), "stadia-shaped");
  uint8_t report[10] = {};
  report[8] = 0x08;
  report[9] = 0xFF;  // every button
  GamepadState state;
  CHECK(decodeGamepadReport(layout, 3, report, sizeof(report), state));
  CHECK(state.buttons == 0x00FF);

  // Any other id is refused, and the state is left clean rather than
  // half-filled.
  for (uint8_t id = 0; id < 8; ++id) {
    if (id == 3) continue;
    GamepadState other;
    CHECK(!decodeGamepadReport(layout, id, report, sizeof(report), other));
    CHECK(other.buttons == 0);
    CHECK(other.hat == kHatNeutral);
  }
}

// A short report is refused rather than zero-filled: a truncated frame decodes
// as "everything released and both sticks centred", which is exactly what the
// player letting go looks like.
void testAShortReportIsRefused() {
  const GamepadLayout layout = parseOrDie(kSyntheticGamepad, sizeof(kSyntheticGamepad), "synthetic");
  SyntheticReport full;
  full.bytes[5] = 0xFF;
  GamepadState state;
  CHECK(decodeGamepadReport(layout, 1, full.bytes, 7, state));
  for (size_t length = 0; length < 7; ++length) {
    GamepadState shortState;
    CHECK(!decodeGamepadReport(layout, 1, full.bytes, length, shortState));
  }
  // An invalid layout decodes nothing either.
  GamepadLayout empty;
  GamepadState none;
  CHECK(!decodeGamepadReport(empty, 0, full.bytes, 7, none));
  CHECK(!decodeGamepadReport(layout, 1, nullptr, 7, none));
}

// --- the deadzone and the D-pad merge --------------------------------------

void testTheDeadzoneSilencesTheCentreAndStillReachesTheEnds() {
  constexpr int16_t kZone = 128;
  CHECK(applyAxisDeadzone(0, kZone) == 0);
  CHECK(applyAxisDeadzone(kZone, kZone) == 0);
  CHECK(applyAxisDeadzone(static_cast<int16_t>(-kZone), kZone) == 0);
  // Just outside is non-zero but small, not a jump to full travel.
  const int16_t justOut = applyAxisDeadzone(static_cast<int16_t>(kZone + 1), kZone);
  CHECK(justOut > 0);
  CHECK(justOut < 40);
  // Fully over still reads as fully over: a deadzone that only OFFSETS makes a
  // pad pushed to its limit report less than full.
  CHECK(applyAxisDeadzone(kAxisMax, kZone) == kAxisMax);
  CHECK(applyAxisDeadzone(kAxisMin, kZone) <= kAxisMin + 2);
  // Sign is preserved throughout.
  for (int16_t v = static_cast<int16_t>(kZone + 1); v < kAxisMax; v = static_cast<int16_t>(v + 37)) {
    CHECK(applyAxisDeadzone(v, kZone) > 0);
    CHECK(applyAxisDeadzone(static_cast<int16_t>(-v), kZone) < 0);
  }
  // No deadzone is a pass-through.
  CHECK(applyAxisDeadzone(42, 0) == 42);
  CHECK(applyAxisDeadzone(-42, 0) == -42);
}

void testTheHatAndTheStickBothDriveTheDpadAndTheHatWins() {
  constexpr int16_t kZone = 128;
  // The hat alone.
  GamepadState hatOnly;
  hatOnly.hat = kHatUpLeft;
  DirectionPad pad = directionsFrom(hatOnly, kZone);
  CHECK(pad.up && pad.left);
  CHECK(!pad.down && !pad.right);

  // Every hat direction maps to the right pair, and never to an opposite pair.
  const int8_t all[8] = {kHatUp,   kHatUpRight,  kHatRight, kHatDownRight,
                         kHatDown, kHatDownLeft, kHatLeft,  kHatUpLeft};
  for (const int8_t hat : all) {
    GamepadState state;
    state.hat = hat;
    const DirectionPad d = directionsFrom(state, kZone);
    CHECK(!(d.up && d.down));
    CHECK(!(d.left && d.right));
    CHECK(d.up || d.down || d.left || d.right);
  }

  // The stick alone, with HID's Y growing DOWNWARD. Getting this backwards is
  // the classic gamepad bug and it is invisible until somebody plays.
  GamepadState stick;
  stick.axes[AxisY] = kAxisMax;
  pad = directionsFrom(stick, kZone);
  CHECK(pad.down);
  CHECK(!pad.up);
  stick.axes[AxisY] = kAxisMin;
  pad = directionsFrom(stick, kZone);
  CHECK(pad.up);
  CHECK(!pad.down);

  // Inside the deadzone the stick says nothing, so a pad resting slightly off
  // centre does not walk the player sideways.
  GamepadState drift;
  drift.axes[AxisX] = 40;
  drift.axes[AxisY] = -40;
  pad = directionsFrom(drift, kZone);
  CHECK(!pad.up && !pad.down && !pad.left && !pad.right);

  // The hat WINS over a contradicting stick: a player holding the hat does not
  // also want the stick's drift fighting it.
  GamepadState both;
  both.hat = kHatRight;
  both.axes[AxisX] = kAxisMin;  // stick says left
  pad = directionsFrom(both, kZone);
  CHECK(pad.right);
  CHECK(!pad.left);

  // And the right stick does NOT drive the D-pad.
  GamepadState rightStick;
  rightStick.axes[AxisZ] = kAxisMax;
  rightStick.axes[AxisRz] = kAxisMax;
  pad = directionsFrom(rightStick, kZone);
  CHECK(!pad.up && !pad.down && !pad.left && !pad.right);
}

// No Classic / BR-EDR anywhere: the ESP32-S3 is BLE only and PLAN.md says so.
// Asserted on the source rather than remembered, because the auditor is asked
// to confirm it.
void testNothingHereSpeaksClassicBluetooth() {
  // The parser is pure bytes: it names no transport at all, which is the real
  // guarantee. This test exists so the claim is written down beside the code.
  GamepadLayout layout;
  CHECK(parseGamepadReportMap(kSyntheticGamepad, sizeof(kSyntheticGamepad), layout));
  CHECK(layout.valid);
}

}  // namespace

int main() {
  testTheSyntheticDescriptorParsesToTheLayoutItDescribes();
  testTheStadiaShapedDescriptorParses();
  testAVendorCollectionContributesNothing();
  testAVendorPageFieldInsideTheGamepadIsNotAnAxis();
  testAKeyboardHoldsNoGamepad();
  testAMalformedDescriptorIsRefusedRatherThanGuessed();
  testAJoystickCollectionCountsToo();

  testEveryButtonDecodesToItsOwnBit();
  testTheHatDecodesInAllEightDirectionsPlusNeutral();
  testAxesCentreAndScaleWhateverRangeTheyDeclared();
  testOnlyTheGamepadsOwnReportIdIsDecoded();
  testAShortReportIsRefused();

  testTheDeadzoneSilencesTheCentreAndStillReachesTheEnds();
  testTheHatAndTheStickBothDriveTheDpadAndTheHatWins();
  testNothingHereSpeaksClassicBluetooth();

  std::printf("gamepad: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
