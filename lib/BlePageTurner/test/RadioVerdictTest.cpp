// radioVerdict, the one answer to "may the radio be on now", row by row.

#include <gtest/gtest.h>

#include "RadioPolicy.h"

namespace bleturner {
namespace {

// A book in front with its page shown, nothing else going on.
RadioInputs reading(const Phase phase) {
  RadioInputs in{};
  in.phase = phase;
  in.enabled = true;
  in.where = Where::Reader;
  in.pageShown = true;
  in.hasBond = true;
  in.heap = {kStartFreeBytes, kMinimumLargestBlockBytes};
  return in;
}

struct Row {
  const char* name;
  RadioInputs in;
  Why want;
};

template <typename F>
RadioInputs with(const Phase phase, F change) {
  RadioInputs in = reading(phase);
  change(in);
  return in;
}

// CROSSRETRO: a gamepad lease, which is the Game Boy app saying the radio is its
// business rather than the page turner's. Tested directly against radioVerdict
// because the Runtime's heapInputs() does not carry the lease at all, so the
// phase restriction below is the only layer a test can actually reach.
TEST(RadioVerdictTest, AGamepadLeaseDecidesPolicyAndNeverPhysics) {
  const auto leased = [](const Phase phase, auto change) {
    RadioInputs in = reading(phase);
    in.gamepadLease = true;
    change(in);
    return in;
  };
  const auto nothing = [](RadioInputs&) {};

  // POLICY: every page-turner reason to refuse stops applying. Each of these
  // would otherwise take the radio away from a player mid-game.
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, nothing)), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.enabled = false; })), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.where = Where::Elsewhere; })), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.hasBond = false; })), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.pageShown = false; })), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.idleStopped = true; })), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.bookIndexing = true; })), Why::Ok);
  EXPECT_EQ(radioVerdict(leased(Phase::Running,
                                [](RadioInputs& i) {
                                  i.linked = false;
                                  i.idleMs = kIdleOffMs * 10;
                                })),
            Why::Ok);

  // PHYSICS: the heap phases are untouched. No lease can make the stack fit,
  // and a lease that reached here would turn a refusal into a start that
  // cannot work -- or, on the S3, into a book with no block left to read.
  // Short in total: HeapLow, which never asks for a restart.
  EXPECT_EQ(radioVerdict(leased(Phase::BeforeStart,
                                [](RadioInputs& i) { i.heap = {kMinimumFreeBytes - 1, kMinimumLargestBlockBytes}; })),
            Why::HeapLow);
  // Enough bytes, no block the stack can take: HeapInPieces.
  EXPECT_EQ(radioVerdict(leased(Phase::BeforeStart,
                                [](RadioInputs& i) { i.heap = {kStartFreeBytes - 1, kMinimumLargestBlockBytes}; })),
            Why::HeapInPieces);
  EXPECT_EQ(radioVerdict(leased(Phase::BeforeStart,
                                [](RadioInputs& i) { i.heap = {kStartFreeBytes, kMinimumLargestBlockBytes - 1}; })),
            Why::HeapInPieces);
  EXPECT_EQ(radioVerdict(leased(Phase::JustStarted,
                                [](RadioInputs& i) { i.heap = {kStartFreeBytes, kMinimumLargestBlockBytes - 1}; })),
            Why::HeapInPieces);

  // And the card is not policy either: a gamepad cannot outrank the filesystem
  // a host is writing to.
  EXPECT_EQ(radioVerdict(leased(Phase::Idle, [](RadioInputs& i) { i.storageBusy = true; })), Why::StorageBusy);
  EXPECT_EQ(radioVerdict(leased(Phase::Running, [](RadioInputs& i) { i.storageBusy = true; })), Why::StorageBusy);

  // No lease: nothing above changed for the page turner.
  RadioInputs plain = reading(Phase::Idle);
  plain.enabled = false;
  EXPECT_EQ(radioVerdict(plain), Why::Off);
}

TEST(RadioVerdictTest, Table) {
  const Row rows[] = {
      // --- Idle: may this book visit ask for the radio ---
      {"idle: shown page", reading(Phase::Idle), Why::Ok},
      {"idle: turned off", with(Phase::Idle, [](RadioInputs& i) { i.enabled = false; }), Why::Off},
      {"idle: card busy", with(Phase::Idle, [](RadioInputs& i) { i.storageBusy = true; }), Why::StorageBusy},
      {"idle: home", with(Phase::Idle, [](RadioInputs& i) { i.where = Where::Elsewhere; }), Why::NotReading},
      {"idle: no remote chosen", with(Phase::Idle, [](RadioInputs& i) { i.hasBond = false; }), Why::NoBond},
      {"idle: page not painted", with(Phase::Idle, [](RadioInputs& i) { i.pageShown = false; }), Why::PageNotShown},
      {"idle: build holds it", with(Phase::Idle, [](RadioInputs& i) { i.heldForBuild = i.idleStopped = true; }),
       Why::BuildNeedsHeap},
      {"idle: idle-stopped", with(Phase::Idle, [](RadioInputs& i) { i.idleStopped = true; }), Why::IdleNoLink},
      {"idle: book indexing", with(Phase::Idle, [](RadioInputs& i) { i.bookIndexing = true; }), Why::Indexing},
      {"idle: heap not asked yet", with(Phase::Idle, [](RadioInputs& i) { i.heap = {0, 0}; }), Why::Ok},
      {"idle: pairing screen skips the book",
       with(Phase::Idle,
            [](RadioInputs& i) {
              i.where = Where::PairingScreen;
              i.pageShown = false;
              i.bookIndexing = true;
            }),
       Why::Ok},
      {"idle: pairing screen still off",
       with(Phase::Idle,
            [](RadioInputs& i) {
              i.where = Where::PairingScreen;
              i.enabled = false;
            }),
       Why::Off},
      {"idle: pairing screen, card busy",
       with(Phase::Idle,
            [](RadioInputs& i) {
              i.where = Where::PairingScreen;
              i.storageBusy = true;
            }),
       Why::StorageBusy},

      // --- BeforeStart: the heap check, both numbers ---
      {"start: exact minimum", reading(Phase::BeforeStart), Why::Ok},
      {"start: one byte short in total",
       with(Phase::BeforeStart, [](RadioInputs& i) { i.heap = {kMinimumFreeBytes - 1, kMinimumLargestBlockBytes}; }),
       Why::HeapLow},
      {"start: block one byte short",
       with(Phase::BeforeStart, [](RadioInputs& i) { i.heap = {kStartFreeBytes, kMinimumLargestBlockBytes - 1}; }),
       Why::HeapInPieces},
      // X3, 27/09/2026: refused every 5 s for good, in the book and on Home alike.
      {"start: X3 heap in pieces", with(Phase::BeforeStart, [](RadioInputs& i) { i.heap = {87308, 23540}; }),
       Why::HeapInPieces},
      // The stack's ~50 KB would leave no 32 KiB block: refused before it comes up, counted as the
      // rollback after the start counted it.
      {"start: too little to leave the reader's block",
       with(Phase::BeforeStart, [](RadioInputs& i) { i.heap = {kStartFreeBytes - 1, kMinimumLargestBlockBytes}; }),
       Why::HeapInPieces},
      // X3, 07/10/2026: started at these numbers, 22,676 free after the stack, then abort().
      {"start: X3 crash heap", with(Phase::BeforeStart, [](RadioInputs& i) { i.heap = {73656, 47092}; }),
       Why::HeapInPieces},
      {"start: short in total is not in pieces",
       with(Phase::BeforeStart,
            [](RadioInputs& i) { i.heap = {kMinimumFreeBytes - 1, kMinimumLargestBlockBytes - 1}; }),
       Why::HeapLow},
      {"start: card busy first",
       with(Phase::BeforeStart,
            [](RadioInputs& i) {
              i.storageBusy = true;
              i.heap = {0, 0};
            }),
       Why::StorageBusy},
      {"start: only heap and card count",
       with(Phase::BeforeStart,
            [](RadioInputs& i) {
              i.enabled = false;
              i.where = Where::Elsewhere;
              i.idleStopped = true;
            }),
       Why::Ok},

      // --- JustStarted: keep the stack only with the reader's block left ---
      {"started: exact block kept", with(Phase::JustStarted, [](RadioInputs& i) { i.heap = {40000, 32768}; }), Why::Ok},
      // The heap check passed, so the bytes were there: a stack that leaves no whole block
      // behind split the heap. It counts toward the restart like a refusal in pieces.
      {"started: block one byte short rolled back",
       with(Phase::JustStarted, [](RadioInputs& i) { i.heap = {50000, 32767}; }), Why::HeapInPieces},
      // X3, 29/09/2026, 5,000-chapter book: 7 of 7 starts rolled back with these numbers.
      {"started: X3 big book", with(Phase::JustStarted, [](RadioInputs& i) { i.heap = {28812, 26612}; }),
       Why::HeapInPieces},
      {"started: card taken meanwhile", with(Phase::JustStarted, [](RadioInputs& i) { i.storageBusy = true; }),
       Why::StorageBusy},

      // --- Running: only off, the card and idleness stop it ---
      {"running: fine", reading(Phase::Running), Why::Ok},
      {"running: turned off", with(Phase::Running, [](RadioInputs& i) { i.enabled = false; }), Why::Off},
      {"running: card busy", with(Phase::Running, [](RadioInputs& i) { i.storageBusy = true; }), Why::StorageBusy},
      {"running: heap never stops it", with(Phase::Running, [](RadioInputs& i) { i.heap = {0, 0}; }), Why::Ok},
      {"running: outside the book it stays", with(Phase::Running, [](RadioInputs& i) { i.where = Where::Elsewhere; }),
       Why::Ok},
      {"running: idle just under the limit", with(Phase::Running, [](RadioInputs& i) { i.idleMs = 29999; }), Why::Ok},
      {"running: idle at the limit", with(Phase::Running, [](RadioInputs& i) { i.idleMs = 30000; }), Why::IdleNoLink},
      {"running: connection activity passes the idle limit",
       with(Phase::Running,
            [](RadioInputs& i) {
              i.connectionBusy = true;
              i.idleMs = kIdleOffMs * 3;
            }),
       Why::Ok},
      {"running: idle long past", with(Phase::Running, [](RadioInputs& i) { i.idleMs = kIdleOffMs * 3; }),
       Why::IdleNoLink},
      {"running: a linked remote is never idle",
       with(Phase::Running,
            [](RadioInputs& i) {
              i.linked = true;
              i.idleMs = kIdleOffMs * 100;
            }),
       Why::Ok},
  };
  for (const Row& row : rows) {
    EXPECT_EQ(static_cast<int>(radioVerdict(row.in)), static_cast<int>(row.want)) << row.name;
  }
}

// The numbers a user sees: changing one changes behaviour on the device.
TEST(RadioVerdictTest, Thresholds) {
  EXPECT_EQ(kMinimumFreeBytes, 65536u);
  EXPECT_EQ(kMinimumLargestBlockBytes, 32768u);
  EXPECT_EQ(kStartFreeBytes, 81920u);
  // The smallest stack in the X3 logs (106,140 free before, 55,496 after): a start the check refuses
  // could not have kept the reader's block.
  EXPECT_LT(kStartFreeBytes - 50644u, kMinimumLargestBlockBytes);
  EXPECT_EQ(kIdleOffMs, 30u * 1000u);
}

TEST(RadioVerdictTest, IdleRearmNeedsBookEntryOrConnectRequest) {
  EXPECT_FALSE(radioRearmWanted(true, false, false, false));
  EXPECT_FALSE(radioRearmWanted(true, false, false, true));
  EXPECT_TRUE(radioRearmWanted(true, true, false, false));
  EXPECT_TRUE(radioRearmWanted(true, false, true, false));
  EXPECT_TRUE(radioRearmWanted(false, false, false, true));
  EXPECT_FALSE(radioRearmWanted(false, false, false, false));
}

}  // namespace
}  // namespace bleturner
