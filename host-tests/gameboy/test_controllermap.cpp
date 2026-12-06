// ControllerMap: the defaults, the learner and the input merge.
//
// The parser in test_gamepad.cpp answers "where in the report are the buttons",
// which is the pad's business. This answers "which of them is A", which is the
// player's -- and the learner is the part that has to be right, because a
// default that is wrong costs a player one trip through it while a learner that
// is wrong costs them the pad.
//
//   host-tests/gameboy/run.sh

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "ControllerMap.h"

using gameboy::ControllerMap;
using gameboy::GbInput;
using gameboy::GbPad;
using gameboy::kUnmapped;
using gameboy::MapLearner;

namespace {

unsigned checks = 0;
#define CHECK(cond)                                                          \
  do {                                                                       \
    ++checks;                                                                \
    if (!(cond)) {                                                           \
      std::fprintf(stderr, "%s:%d: FAILED %s\n", __FILE__, __LINE__, #cond); \
      std::abort();                                                          \
    }                                                                        \
  } while (0)

freeink::GamepadState stateWith(const uint16_t buttons, const int8_t hat = freeink::kHatNeutral, const int16_t x = 0,
                                const int16_t y = 0) {
  freeink::GamepadState s{};
  s.buttons = buttons;
  s.hat = hat;
  s.axes[freeink::AxisX] = x;
  s.axes[freeink::AxisY] = y;
  return s;
}

void testAnEmptyMapIsEmptyAndSaysSo() {
  ControllerMap m{};
  for (size_t i = 0; i < gameboy::kGbInputs; ++i) CHECK(m.button[i] == kUnmapped);
  CHECK(!m.mapped(GbInput::A));
  CHECK(!m.playable());

  // The four directions staying unmapped is NOT a reason to call a mapping
  // unplayable: the hat drives them.
  m.set(GbInput::A, 0);
  m.set(GbInput::B, 1);
  m.set(GbInput::Start, 2);
  m.set(GbInput::Select, 3);
  CHECK(m.playable());
  CHECK(!m.mapped(GbInput::Up));
}

void testTheDefaultTablesArePinnedByName() {
  // Literal values, so a CHECKPOINT 3a capture that contradicts them changes
  // one table and one row here rather than quietly drifting.
  const char* label = nullptr;
  ControllerMap stadia = gameboy::defaultMapFor("Stadia Controller rev. A", &label);
  CHECK(std::strcmp(label, "Stadia") == 0);
  CHECK(stadia.at(GbInput::A) == 0);
  CHECK(stadia.at(GbInput::B) == 1);
  CHECK(stadia.at(GbInput::Start) == 9);
  CHECK(stadia.at(GbInput::Select) == 8);
  CHECK(stadia.playable());

  ControllerMap xbox = gameboy::defaultMapFor("Xbox Wireless Controller", &label);
  CHECK(std::strcmp(label, "Xbox") == 0);
  CHECK(xbox.at(GbInput::A) == 0);
  CHECK(xbox.at(GbInput::B) == 1);
  CHECK(xbox.at(GbInput::Start) == 11);
  CHECK(xbox.at(GbInput::Select) == 10);
  CHECK(xbox.playable());

  // Case and position in the name do not matter: pads advertise themselves
  // inconsistently, and "8BitDo Xbox mode" is the sort of name that turns up.
  CHECK(gameboy::defaultMapFor("XBOX ELITE").at(GbInput::Start) == 11);
  CHECK(gameboy::defaultMapFor("my stadia pad").at(GbInput::Start) == 9);

  // Anything else is playable too, because a pad that gets a player into a
  // game and needs correcting beats a pad that does nothing.
  ControllerMap unknown = gameboy::defaultMapFor("DualSense Wireless Controller", &label);
  CHECK(std::strcmp(label, "generic") == 0);
  CHECK(unknown.playable());

  // A nameless pad -- the scan lists those by address -- must not crash the
  // lookup. It is the generic table.
  CHECK(gameboy::defaultMapFor(nullptr).playable());
  CHECK(gameboy::defaultMapFor("").playable());

  // No default maps two Game Boy inputs to one pad button: that would lose an
  // input with nothing on screen to say so.
  for (const char* name : {"Stadia", "Xbox", "whatever"}) {
    ControllerMap m = gameboy::defaultMapFor(name);
    for (size_t i = 0; i < gameboy::kGbInputs; ++i) {
      for (size_t j = i + 1; j < gameboy::kGbInputs; ++j) {
        if (m.button[i] == kUnmapped) continue;
        CHECK(m.button[i] != m.button[j]);
      }
    }
  }
}

void testTheLearnerAsksForFourInputsAndTakesRisingEdges() {
  MapLearner l;
  l.start(false);
  CHECK(l.running());
  CHECK(!l.done());
  CHECK(l.asking() == GbInput::A);

  // The FIRST report is a baseline, never an answer. A player who starts the
  // learner by tapping the pad's A button is still holding it when the first
  // report arrives, and that press must not answer the question it opened.
  CHECK(!l.offer(0x0001));
  CHECK(l.asking() == GbInput::A);
  // Still held: no edge, no answer.
  CHECK(!l.offer(0x0001));
  CHECK(l.asking() == GbInput::A);
  // Released, then pressed again: that is an answer.
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));
  CHECK(l.result().at(GbInput::A) == 0);
  CHECK(l.asking() == GbInput::B);

  // The same HELD press cannot answer the next question: its rising edge is
  // already spent.
  CHECK(!l.offer(0x0001));
  CHECK(!l.offer(0x0001));
  CHECK(l.asking() == GbInput::B);

  CHECK(l.offer(0x0003));  // button 2 goes down beside the held button 1
  CHECK(l.result().at(GbInput::B) == 1);
  CHECK(l.asking() == GbInput::Start);

  CHECK(!l.offer(0x0003));
  CHECK(l.offer(0x0083));  // bit 7
  CHECK(l.result().at(GbInput::Start) == 7);
  CHECK(l.asking() == GbInput::Select);

  CHECK(!l.offer(0x0083));
  CHECK(l.offer(0x0183));  // bit 8
  CHECK(l.result().at(GbInput::Select) == 8);

  // Four inputs, then done. The directions were not asked for, which is right
  // for a pad with a hat.
  CHECK(!l.running());
  CHECK(l.done());
  CHECK(l.result().playable());
  CHECK(!l.result().mapped(GbInput::Up));
  // A report after the end changes nothing.
  CHECK(!l.offer(0xFFFF));
}

void testAReleaseAndAPressInOneReportStillCounts() {
  // Reports arrive on the pad's schedule, not the player's. Releasing A and
  // pressing B between two reports sends ONE report with B down and A up, and
  // that is an ordinary way to answer a question -- a player should not have to
  // press B twice because of how the samples happened to land.
  //
  // This is the case a per-question baseline would swallow, which is why there
  // is no per-question baseline.
  MapLearner l;
  l.start(false);
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));  // A = bit 0
  CHECK(l.asking() == GbInput::B);

  CHECK(l.offer(0x0002));  // A up and B down in the same report
  CHECK(l.result().at(GbInput::B) == 1);
  CHECK(l.asking() == GbInput::Start);

  // And the held-button protection is untouched by that: B is still down, and
  // it must not answer Start.
  CHECK(!l.offer(0x0002));
  CHECK(!l.offer(0x0002));
  CHECK(l.asking() == GbInput::Start);
  CHECK(!l.result().mapped(GbInput::Start));

  // A third input arriving beside the two already held is a rising edge, so it
  // answers.
  CHECK(l.offer(0x0006));  // bit 2 joins the held bit 1
  CHECK(l.result().at(GbInput::Start) == 2);
}

void testOneLongPressCannotFillEveryInput() {
  // The failure this guards against: a player holds A down, and four
  // consecutive reports with the same bit set map A, B, Start and Select all to
  // it. Without the rising-edge rule that is exactly what happens.
  MapLearner l;
  l.start(false);
  for (int i = 0; i < 50; ++i) l.offer(0x0001);
  CHECK(l.running());
  CHECK(l.asking() == GbInput::A);
  CHECK(!l.result().mapped(GbInput::B));
}

void testAButtonAlreadyUsedIsRefusedRatherThanStolen() {
  MapLearner l;
  l.start(false);
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));  // A = bit 0
  CHECK(l.asking() == GbInput::B);

  // The player presses the same button again. Assigning it would silently take
  // A away from them, with the learner cheerfully moving on.
  CHECK(!l.offer(0x0000));
  CHECK(!l.offer(0x0001));
  CHECK(l.asking() == GbInput::B);
  CHECK(l.result().at(GbInput::A) == 0);
  CHECK(!l.result().mapped(GbInput::B));

  // A different button is taken.
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0002));
  CHECK(l.result().at(GbInput::B) == 1);

  // Two bits rising at once where one is used: the unused one is taken, not the
  // whole report refused.
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0005));  // bit 0 (used by A) and bit 2
  CHECK(l.result().at(GbInput::Start) == 2);
}

void testSkipLeavesAnInputUnmappedAndMovesOn() {
  MapLearner l;
  l.start(false);
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0002));
  CHECK(l.asking() == GbInput::Start);
  l.skip();
  CHECK(l.asking() == GbInput::Select);
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0004));
  CHECK(l.done());
  CHECK(!l.result().mapped(GbInput::Start));
  // A skipped input makes the mapping unplayable, which is what the Controllers
  // screen needs to know to warn rather than to claim the pad is ready.
  CHECK(!l.result().playable());
}

void testSkippingEverythingStillEnds() {
  MapLearner l;
  l.start(false);
  for (int i = 0; i < 4; ++i) l.skip();
  CHECK(l.done());
  CHECK(!l.running());
  for (size_t i = 0; i < gameboy::kGbInputs; ++i) CHECK(l.result().button[i] == kUnmapped);
}

void testADirectionlessPadIsAskedForItsDirectionsToo() {
  // A pad whose descriptor declared neither a hat nor axes has nothing to drive
  // the D-pad, so the directions have to be buttons.
  MapLearner l;
  l.start(true);
  const GbInput order[] = {GbInput::A,  GbInput::B,    GbInput::Start, GbInput::Select,
                           GbInput::Up, GbInput::Down, GbInput::Left,  GbInput::Right};
  for (uint8_t i = 0; i < 8; ++i) {
    CHECK(l.running());
    CHECK(l.asking() == order[i]);
    CHECK(!l.offer(0x0000));
    CHECK(l.offer(static_cast<uint16_t>(1u << i)));
  }
  CHECK(l.done());
  for (uint8_t i = 0; i < 8; ++i) CHECK(l.result().at(order[i]) == i);
}

void testCancelAbandonsTheLearnerWithoutFinishing() {
  MapLearner l;
  l.start(false);
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));
  l.cancel();
  CHECK(!l.running());
  // NOT done: the caller must be able to tell "the player gave up" from "the
  // player finished", because only the second should be saved.
  CHECK(!l.done());
  CHECK(!l.offer(0x0002));
}

void testTheLearnerStartsOverCleanly() {
  MapLearner l;
  l.start(false);
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));
  // A second run must not inherit the first one's assignments, or the used-bit
  // check would refuse the very button the player is now trying to map.
  l.start(false);
  CHECK(l.asking() == GbInput::A);
  CHECK(!l.result().mapped(GbInput::A));
  CHECK(!l.offer(0x0000));
  CHECK(l.offer(0x0001));
  CHECK(l.result().at(GbInput::A) == 0);
}

void testAReportThroughAMapping() {
  const ControllerMap m = gameboy::defaultMapFor("Xbox Wireless Controller");

  GbPad p = gameboy::fromGamepad(m, stateWith(1u << 0), 64);
  CHECK(p.a && !p.b && !p.start && !p.select);
  CHECK(!p.up && !p.down && !p.left && !p.right);

  p = gameboy::fromGamepad(m, stateWith(1u << 11), 64);
  CHECK(p.start && !p.select && !p.a);
  p = gameboy::fromGamepad(m, stateWith(1u << 10), 64);
  CHECK(p.select && !p.start);

  // A and B together, which a Game Boy game asks for constantly.
  p = gameboy::fromGamepad(m, stateWith((1u << 0) | (1u << 1)), 64);
  CHECK(p.a && p.b);

  // A button nothing is mapped to does nothing.
  p = gameboy::fromGamepad(m, stateWith(1u << 6), 64);
  CHECK(!p.any());

  // An unmapped input is never pressed, whatever the report says.
  ControllerMap empty{};
  CHECK(!gameboy::fromGamepad(empty, stateWith(0xFFFF), 64).any());
}

void testTheHatAndTheStickBothDriveTheDpad() {
  const ControllerMap m = gameboy::defaultMapFor("Xbox Wireless Controller");

  // The hat, all eight directions plus neutral. Diagonals press two.
  const struct {
    int8_t hat;
    bool up, down, left, right;
  } hats[] = {
      {freeink::kHatUp, true, false, false, false},       {freeink::kHatUpRight, true, false, false, true},
      {freeink::kHatRight, false, false, false, true},    {freeink::kHatDownRight, false, true, false, true},
      {freeink::kHatDown, false, true, false, false},     {freeink::kHatDownLeft, false, true, true, false},
      {freeink::kHatLeft, false, false, true, false},     {freeink::kHatUpLeft, true, false, true, false},
      {freeink::kHatNeutral, false, false, false, false},
  };
  for (const auto& h : hats) {
    const GbPad p = gameboy::fromGamepad(m, stateWith(0, h.hat), 64);
    CHECK(p.up == h.up && p.down == h.down && p.left == h.left && p.right == h.right);
  }

  // The stick, with the hat neutral. Y is DOWN-positive in HID, which is the
  // sign error worth having a test for.
  GbPad p = gameboy::fromGamepad(m, stateWith(0, freeink::kHatNeutral, 0, -freeink::kAxisMax), 64);
  CHECK(p.up && !p.down);
  p = gameboy::fromGamepad(m, stateWith(0, freeink::kHatNeutral, 0, freeink::kAxisMax), 64);
  CHECK(p.down && !p.up);
  p = gameboy::fromGamepad(m, stateWith(0, freeink::kHatNeutral, -freeink::kAxisMax, 0), 64);
  CHECK(p.left && !p.right);
  p = gameboy::fromGamepad(m, stateWith(0, freeink::kHatNeutral, freeink::kAxisMax, 0), 64);
  CHECK(p.right && !p.left);

  // A stick resting near centre must not press anything: a worn stick sits a
  // little off zero, and without the deadzone a game walks on its own.
  p = gameboy::fromGamepad(m, stateWith(0, freeink::kHatNeutral, 20, -20), 200);
  CHECK(!p.any());
}

void testMappedDirectionButtonsAddToTheHatRatherThanReplaceIt() {
  ControllerMap m = gameboy::defaultMapFor("Xbox Wireless Controller");
  m.set(GbInput::Up, 12);

  // The button alone.
  GbPad p = gameboy::fromGamepad(m, stateWith(1u << 12), 64);
  CHECK(p.up);
  // The hat alone still works.
  p = gameboy::fromGamepad(m, stateWith(0, freeink::kHatUp), 64);
  CHECK(p.up);
  // And the hat pointing elsewhere while the button is held presses both,
  // rather than one silently cancelling the other.
  p = gameboy::fromGamepad(m, stateWith(1u << 12, freeink::kHatDown), 64);
  CHECK(p.up && p.down);
}

void testTheMergeIsEverythingAtOnce() {
  GbPad pad{};
  pad.left = true;
  GbPad touch{};
  touch.b = true;
  GbPad keys{};
  keys.a = true;

  // PLAN.md task 6: a finger on the touch D-pad, a side key held, and a
  // controller, all at once.
  const GbPad all = gameboy::merge(gameboy::merge(pad, touch), keys);
  CHECK(all.left && all.a && all.b);
  CHECK(!all.right && !all.up && !all.down);

  // Touching the screen must not switch the controller off, which is the whole
  // reason the merge is OR and not a notion of which device is in charge.
  GbPad padRight{};
  padRight.right = true;
  GbPad touchLeft{};
  touchLeft.left = true;
  const GbPad both = gameboy::merge(padRight, touchLeft);
  CHECK(both.left && both.right);

  // EVERY field, from EITHER side. Found by mutation: a merge that returned
  // `a.up` instead of `a.up || b.up` passed the cases above, because none of
  // them pressed up on the second operand -- so the field a player uses most
  // was the one the tests did not cover. One loop over all eight, both ways
  // round, is the only honest shape for this.
  bool* const fields[] = {&pad.up, &pad.down, &pad.left, &pad.right, &pad.a, &pad.b, &pad.start, &pad.select};
  for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
    GbPad one{};
    bool* const oneFields[] = {&one.up, &one.down, &one.left, &one.right, &one.a, &one.b, &one.start, &one.select};
    *oneFields[i] = true;
    for (const bool firstOperand : {true, false}) {
      const GbPad got = firstOperand ? gameboy::merge(one, GbPad{}) : gameboy::merge(GbPad{}, one);
      const bool* const gotFields[] = {&got.up, &got.down, &got.left,  &got.right,
                                       &got.a,  &got.b,    &got.start, &got.select};
      for (size_t j = 0; j < sizeof(gotFields) / sizeof(gotFields[0]); ++j) {
        CHECK(*gotFields[j] == (i == j));
      }
    }
  }

  // Nothing plus nothing is nothing, and merge is commutative -- worth a line
  // because the activity merges in whatever order its inputs arrive.
  CHECK(!gameboy::merge(GbPad{}, GbPad{}).any());
  const GbPad ab = gameboy::merge(pad, touch);
  const GbPad ba = gameboy::merge(touch, pad);
  CHECK(std::memcmp(&ab, &ba, sizeof(GbPad)) == 0);
}

}  // namespace

int main() {
  testAnEmptyMapIsEmptyAndSaysSo();
  testTheDefaultTablesArePinnedByName();
  testTheLearnerAsksForFourInputsAndTakesRisingEdges();
  testAReleaseAndAPressInOneReportStillCounts();
  testOneLongPressCannotFillEveryInput();
  testAButtonAlreadyUsedIsRefusedRatherThanStolen();
  testSkipLeavesAnInputUnmappedAndMovesOn();
  testSkippingEverythingStillEnds();
  testADirectionlessPadIsAskedForItsDirectionsToo();
  testCancelAbandonsTheLearnerWithoutFinishing();
  testTheLearnerStartsOverCleanly();
  testAReportThroughAMapping();
  testTheHatAndTheStickBothDriveTheDpad();
  testMappedDirectionButtonsAddToTheHatRatherThanReplaceIt();
  testTheMergeIsEverythingAtOnce();
  std::printf("gameboy: controller mapping, learner and input merge passed (%u checks)\n", checks);
  return 0;
}
