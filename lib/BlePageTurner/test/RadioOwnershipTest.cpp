// CROSSRETRO, PLAN.md item 5's host test: "Radio ownership: entering and leaving
// the game restores page-turner mode."
//
// There is ONE radio. The Game Boy app borrows it for a gamepad and gives it
// back, and the thing that must survive that round trip is the reader: a player
// who quits a game and opens a book has to find their page turner working, and
// a player who starts a game has to find their controller working even though
// none of the page turner's conditions are true on a game screen.
//
// So these tests are written from the reader's side as much as the game's. Each
// one ends by proving the page turner is back in charge, not merely that the
// lease flag flipped.

#include <gtest/gtest.h>

#include <cstring>

#include "Fakes.h"
#include "Runtime.h"

namespace {

using bleturner::Config;
using bleturner::Scene;
using bleturner::Where;
using bleturner::Why;
using fake::host;
using fake::radio;

class RadioOwnershipTest : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    config.enabled = 1;
    std::strcpy(config.peerAddr, "7d:de:5c:bd:ae:ca");
    bleturner::begin(fake::hostFns(), config);
    radio().queueStarts = true;
  }
  bool pass(const Scene& s) {
    const bool acted = bleturner::tick(s);
    if (radio().startQueued) radio().runStart();
    return acted;
  }
  // The Game Boy app's screen: not the reader, not Home. What the host reports
  // for any activity that is not one of those.
  static Scene game() {
    Scene s{};
    s.where = Where::Elsewhere;
    s.visit = 7;
    return s;
  }
  // What the app does on the way in and on the way out. Starts are queued in
  // these tests, so the take has to run its start like a pass does.
  bool enterGame() {
    const bool took = bleturner::takeRadioForGamepad();
    if (radio().startQueued) radio().runStart();
    return took;
  }
  Config config{};
};

TEST_F(RadioOwnershipTest, AGameScreenCannotStartTheRadioWithoutALease) {
  // The baseline this is all measured against: on a screen that is not the
  // reader, the page turner's own rules keep the radio off. That is why the app
  // needs a lease at all.
  pass(game());
  EXPECT_FALSE(radio().running);
  EXPECT_EQ(bleturner::why(), Why::NotReading);
}

TEST_F(RadioOwnershipTest, TheLeaseStartsTheRadioOnAScreenThatIsNotTheReader) {
  ASSERT_TRUE(enterGame());
  EXPECT_TRUE(radio().running);
  EXPECT_TRUE(bleturner::gamepadLeaseHeld());

  // And the main loop keeps running underneath, reporting a game screen. The
  // radio must survive every pass: this is the test that would catch a tick
  // that quietly stops a radio it does not recognise as its own.
  for (int i = 0; i < 20; ++i) pass(game());
  EXPECT_TRUE(radio().running);
  EXPECT_EQ(bleturner::why(), Why::Ok);
}

TEST_F(RadioOwnershipTest, TheLeaseHoldsEvenWithThePageTurnerSwitchedOff) {
  // A player who never uses a page turner still wants a gamepad. Their reader
  // setting has nothing to say about it.
  config.enabled = 0;
  ASSERT_TRUE(enterGame());
  EXPECT_TRUE(radio().running);
  for (int i = 0; i < 5; ++i) pass(game());
  EXPECT_TRUE(radio().running);
}

TEST_F(RadioOwnershipTest, TheLeaseHoldsWithNoPageTurnerEverChosen) {
  // No bond, so the reader would say NoBond and keep the radio off. The game is
  // about to pair a controller, which is how a first bond gets made at all.
  config.peerAddr[0] = '\0';
  ASSERT_TRUE(enterGame());
  EXPECT_TRUE(radio().running);
}

TEST_F(RadioOwnershipTest, APlayerHoldingAControllerIsNeverIdle) {
  // The radio stops after kIdleOffMs with nothing connected, which is right for
  // a reader lying on a table and wrong for a game: a player may take longer
  // than 30 seconds to pick a controller out of the list and press its pairing
  // button.
  ASSERT_TRUE(enterGame());
  radio().connected = false;
  radio().now += bleturner::kIdleOffMs * 4;
  for (int i = 0; i < 5; ++i) pass(game());
  EXPECT_TRUE(radio().running);
}

TEST_F(RadioOwnershipTest, ReleasingHandsPageTurnerModeBackToTheReader) {
  ASSERT_TRUE(enterGame());
  radio().connected = true;  // a gamepad is linked
  pass(game());
  ASSERT_TRUE(radio().running);

  // The app quits.
  radio().connected = false;
  bleturner::releaseRadioForGamepad();
  EXPECT_FALSE(bleturner::gamepadLeaseHeld());
  // The radio is STOPPED, not handed over warm: the stack is still bonded and
  // subscribed to a gamepad, and the reader's remote needs its own start.
  EXPECT_FALSE(radio().running);

  // The reader comes back and gets its radio, by its own rules, as if the game
  // had never run. This is the assertion PLAN.md asks for.
  const unsigned beginsBefore = radio().beginCalls;
  pass(fake::reading(8));
  EXPECT_TRUE(radio().running);
  EXPECT_GT(radio().beginCalls, beginsBefore);
  EXPECT_EQ(bleturner::why(), Why::Ok);
}

TEST_F(RadioOwnershipTest, ReleasingWithoutALeaseDoesNotTouchAReadersRadio) {
  // The app's exit path runs on several routes (quit, sleep, a crash handler),
  // so release may be called when no lease is held. It must then be nothing at
  // all -- not a stop that takes the reader's radio down with it.
  pass(fake::reading(1));
  ASSERT_TRUE(radio().running);
  const unsigned endsBefore = radio().endCalls;
  bleturner::releaseRadioForGamepad();
  EXPECT_TRUE(radio().running);
  EXPECT_EQ(radio().endCalls, endsBefore);
}

TEST_F(RadioOwnershipTest, SleepDropsALeaseTheAppDidNotRelease) {
  // A crash or an unforeseen exit on the emulator screen must not leave the
  // reader's radio owned by a game that is gone, because nothing would ever
  // give page-turner mode back.
  ASSERT_TRUE(enterGame());
  ASSERT_TRUE(bleturner::gamepadLeaseHeld());

  EXPECT_TRUE(bleturner::beforeSleep(1000));
  EXPECT_FALSE(bleturner::gamepadLeaseHeld());
  EXPECT_FALSE(radio().running);

  // Waking into a book: the page turner, not the game.
  pass(fake::reading(2));
  EXPECT_TRUE(radio().running);
  EXPECT_EQ(bleturner::why(), Why::Ok);
}

TEST_F(RadioOwnershipTest, ACardHandedToUsbStillWinsOverALease) {
  // The one thing a lease may not override. The card is not policy: a gamepad
  // cannot be more important than the filesystem the host is writing to.
  ASSERT_TRUE(enterGame());
  ASSERT_TRUE(radio().running);

  Scene s = game();
  s.storageBusy = true;
  pass(s);
  EXPECT_FALSE(radio().running);
  EXPECT_EQ(bleturner::why(), Why::StorageBusy);
  // And the lease is still held, so the app knows the radio is still its
  // business once the card comes back rather than silently losing its claim.
  EXPECT_TRUE(bleturner::gamepadLeaseHeld());
}

TEST_F(RadioOwnershipTest, AStartTheHeapRefusedUnderALeaseIsRetriedAndRecovers) {
  // The card took the radio down mid-game, and when it came back the heap was
  // too small to start the stack again. Two ways to get this wrong: re-spawning
  // the start on every main-loop pass (an error line per pass), or never trying
  // again, which leaves a gamepad that cannot reconnect until the player leaves
  // the game. The answer is the retry block: a few spaced attempts.
  ASSERT_TRUE(enterGame());
  Scene busy = game();
  busy.storageBusy = true;
  pass(busy);
  ASSERT_FALSE(radio().running);
  ASSERT_TRUE(bleturner::gamepadLeaseHeld());

  const bleturner::Heap roomy = host().heap;
  host().heap = {1000, 1000};
  const auto startsLogged = [] {
    size_t n = 0;
    for (const auto& line : host().logs) n += line.find("Reader BLE start requested") != std::string::npos;
    return n;
  };
  const size_t startsBefore = startsLogged();
  for (int i = 0; i < 200; ++i) {  // 20 s of main loop at 10 Hz
    pass(game());
    radio().now += 100;
  }
  EXPECT_FALSE(radio().running);
  const size_t attempts = startsLogged() - startsBefore;
  EXPECT_GE(attempts, 2u);  // retried, not given up after one refusal
  EXPECT_LE(attempts, 8u);  // spaced, not once per pass

  host().heap = roomy;
  for (int i = 0; i < 100 && !radio().running; ++i) {  // up to 10 s
    pass(game());
    radio().now += 100;
  }
  EXPECT_TRUE(radio().running);
  EXPECT_TRUE(bleturner::gamepadLeaseHeld());
}

TEST_F(RadioOwnershipTest, AFailedTakeLeavesNothingToRelease) {
  // The stack itself fails to come up -- the radio is gone, busy or broken,
  // which is a different failure from the heap one below. Either way a lease
  // left behind by a failed take would keep the reader's rules switched off
  // forever after.
  radio().beginResult = false;
  EXPECT_FALSE(enterGame());
  EXPECT_FALSE(bleturner::gamepadLeaseHeld());
  EXPECT_FALSE(radio().running);

  // So the reader is immediately back in charge.
  radio().beginResult = true;
  pass(fake::reading(3));
  EXPECT_TRUE(radio().running);
}

TEST_F(RadioOwnershipTest, AHeapTooSmallRefusesTheTakeAndKeepsNoLease) {
  // A lease is policy, and the heap is not. The stack needs its bytes whoever
  // is asking, so a game on a device whose heap cannot hold the radio gets a
  // refusal -- and critically, no lease is left behind, because one that
  // outlived a failed take would switch the reader's own rules off for good.
  host().heap = {bleturner::kStartFreeBytes - 1, bleturner::kMinimumLargestBlockBytes};
  EXPECT_FALSE(enterGame());
  EXPECT_FALSE(bleturner::gamepadLeaseHeld());
  EXPECT_FALSE(radio().running);

  // The reader, on the same small heap, is refused for the same reason -- not
  // because a stale lease is confusing it.
  pass(fake::reading(2));
  EXPECT_FALSE(radio().running);
  host().heap = {81920, 32768};
  pass(fake::reading(3));
  EXPECT_TRUE(radio().running);
}

TEST_F(RadioOwnershipTest, APageTurnerBondedBeforeTheGameReconnectsAfterward) {
  // PLAN.md task 7, end to end: the page turner is linked, a game runs, and the
  // page turner is linked again afterwards without being paired again.
  pass(fake::reading(1));
  ASSERT_TRUE(radio().running);
  radio().connected = true;
  radio().addr = "7d:de:5c:bd:ae:ca";
  radio().name = "page turner";
  pass(fake::reading(1));
  ASSERT_STREQ(bleturner::linked().addr, "7d:de:5c:bd:ae:ca");

  // Into the game. The host stops the radio on the screen change, as it does
  // for every screen change (ActivityManager calls beforeScreenChange).
  radio().connected = false;
  ASSERT_TRUE(bleturner::beforeScreenChange(0, false));
  ASSERT_TRUE(enterGame());
  radio().connected = true;
  radio().addr = "aa:bb:cc:dd:ee:ff";  // the gamepad
  radio().name = "Stadia controller";
  pass(game());

  // Out of the game.
  bleturner::releaseRadioForGamepad();
  radio().connected = false;
  radio().addr.clear();
  radio().name.clear();

  // The reader's remote is still a bond -- the game never forgot it -- and the
  // new visit arms a reconnect to the chosen address rather than a scan.
  const unsigned armsBefore = radio().armCalls;
  // Two passes: the first asks for the start (queued, run on its own task), and
  // the reconnect is armed by the first pass that finds the radio actually up.
  pass(fake::reading(9));
  ASSERT_TRUE(radio().running);
  pass(fake::reading(9));
  EXPECT_GT(radio().armCalls, armsBefore);
  EXPECT_EQ(radio().armedAddr, "7d:de:5c:bd:ae:ca");
}

TEST_F(RadioOwnershipTest, PairingWorksFromTheGameWithThePageTurnerSwitchedOff) {
  // The Controllers screen pairs through bleturner::pair(), which refused
  // everything when the page turner was switched off. A lease is the app saying
  // the radio is its business now.
  config.enabled = 0;
  ASSERT_TRUE(enterGame());
  EXPECT_TRUE(bleturner::pair("aa:bb:cc:dd:ee:ff", "Stadia controller"));
  EXPECT_EQ(radio().connects.size(), 1u);

  // Without a lease and switched off, it still refuses: the lease is what
  // changed, not the rule.
  bleturner::releaseRadioForGamepad();
  EXPECT_FALSE(bleturner::pair("aa:bb:cc:dd:ee:ff", "Stadia controller"));
}

}  // namespace
