// MAHJONG over the nearby link (MahjongLink.h): two people at seats 0 and 2 of
// the host's table, two device players, and a shared state that is only the
// hand's start and the people's decisions.
//
// The property everything rests on: replaying the log on the host's table and
// on the guest's (turned two seats) gives the SAME table, after every decision,
// for whole matches. If it ever does not, the two devices would be playing
// different games and neither would know.

#include <cstdio>
#include <cstring>

#include "MahjongLink.h"

namespace {

int checks = 0;
int failed = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failed;                                                   \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

using mj4::Game;

// Seat `s` on the host's table is seat (s + 2) % 4 on the guest's.
bool sameTableTurned(const Game& host, const Game& guest) {
  if (host.phase != guest.phase || host.wallPos != guest.wallPos || host.wallEnd != guest.wallEnd) return false;
  if (std::memcmp(host.wall, guest.wall, sizeof(host.wall)) != 0) return false;
  if ((host.turn + 2) % 4 != guest.turn || (host.dealer + 2) % 4 != guest.dealer) return false;
  if (host.discard != guest.discard || host.drawn != guest.drawn) return false;
  for (int s = 0; s < mj4::kSeats; ++s) {
    const mj4::Player& a = host.players[s];
    const mj4::Player& b = guest.players[(s + 2) % 4];
    if (std::memcmp(a.counts, b.counts, sizeof(a.counts)) != 0) return false;
    if (a.meldCount != b.meldCount || a.discardCount != b.discardCount || a.score != b.score) return false;
    if (std::memcmp(a.discards, b.discards, a.discardCount) != 0) return false;
  }
  if (host.phase == mj4::Phase::Over && host.result.winner != mj4::kNoSeat) {
    if ((host.result.winner + 2) % 4 != guest.result.winner) return false;
  }
  return true;
}

// What a person does when asked, on the table they see: the device's discard,
// and the first claim on offer, so that claims of every kind are exercised.
uint8_t decide(const Game& game, const int seat, const uint32_t salt) {
  if (game.phase == mj4::Phase::Act) {
    if (mj4::canSelfDraw(game, seat)) return mj4link::move::kSelfDraw;
    uint8_t kinds[4];
    if (mj4::concealedKongs(game, kinds, seat) > 0 && salt % 2 == 0) return mj4link::move::kKong + kinds[0];
    return mj4::suggestDiscard(game, seat);
  }
  const mj4::Options o = mj4::claimOptions(game, seat);
  if (o.win) return mj4link::move::kWin;
  if (salt % 3 == 0) return mj4link::move::kPass;
  if (o.kong) return mj4link::move::kClaimKong;
  if (o.pung) return mj4link::move::kPung;
  if (o.chowCount > 0) return static_cast<uint8_t>(mj4link::move::kChow + o.chows[salt % o.chowCount]);
  return mj4link::move::kPass;
}

void wholeMatchesAgreeOnBothTables() {
  int hands = 0;
  int handsWonByPeople = 0;
  int decisionsMost = 0;
  for (uint32_t seed = 1; seed <= 40; ++seed) {
    mj4link::State state;
    mj4link::beginMatch(state, seed * 7919u, seed % 2 ? mj4::Level::Normal : mj4::Level::Easy);
    int guard = 0;
    while (!mj4link::matchOver(state) && guard++ < 50) {
      // One hand, decision by decision. The device that has the decision is
      // whichever one's person seat 0 is on its own table.
      for (int step = 0; step < 400; ++step) {
        Game host;
        Game guest;
        CHECK(mj4link::replay(state, 0, host));
        CHECK(mj4link::replay(state, mj4link::kGuestTurn, guest));
        CHECK(sameTableTurned(host, guest));
        const int seat = mj4link::pendingSeat(host);
        if (seat == mj4::kNoSeat) {
          CHECK(host.phase == mj4::Phase::Over);
          ++hands;
          if (host.result.winner == 0 || host.result.winner == 2) ++handsWonByPeople;
          if (state.count > decisionsMost) decisionsMost = state.count;
          // Either device may start the next hand, from its own table: both
          // must write the same state.
          mj4link::State fromHost = state;
          mj4link::State fromGuest = state;
          mj4link::nextHand(fromHost, host, 0);
          mj4link::nextHand(fromGuest, guest, mj4link::kGuestTurn);
          CHECK(std::memcmp(&fromHost, &fromGuest, sizeof(fromHost)) == 0);
          state = fromHost;
          break;
        }
        CHECK(seat == 0 || seat == 2);
        // The person decides on THEIR table: the host's person is seat 0
        // there, the guest's is seat 0 on the guest's table.
        const Game& theirs = seat == 0 ? host : guest;
        const uint8_t m = decide(theirs, 0, seed + static_cast<uint32_t>(step));
        Game check = theirs;
        CHECK(mj4link::apply(check, m));
        CHECK(mj4link::append(state, m));
      }
    }
    CHECK(mj4link::matchOver(state));
    int total = 0;
    for (const int16_t s : state.score) total += s;
    CHECK(total == 0);
  }
  std::printf("link: %d hands, %d won by the people, most decisions in a hand %d of %d\n", hands, handsWonByPeople,
              decisionsMost, mj4link::kLogBytes);
  CHECK(hands >= 40 * mj4link::kMatchHands);
  CHECK(handsWonByPeople > 0);
  CHECK(decisionsMost < mj4link::kLogBytes / 2);
}

void aBadLogIsRefused() {
  mj4link::State state;
  mj4link::beginMatch(state, 12345u, mj4::Level::Normal);
  Game game;
  CHECK(mj4link::replay(state, 0, game));
  // A claim answer when the hand is waiting for a discard is not a move there.
  CHECK(mj4link::append(state, mj4link::move::kPung));
  CHECK(!mj4link::replay(state, 0, game));
}

void soloStillHasOnePerson() {
  Game game;
  mj4::newMatch(game, 99u);
  CHECK(game.humans == 1);
  CHECK(mj4::isHuman(game, 0));
  CHECK(!mj4::isHuman(game, 2));
}

}  // namespace

int main() {
  wholeMatchesAgreeOnBothTables();
  aBadLogIsRefused();
  soloStillHasOnePerson();
  std::printf("mahjong link: %d checks, %d failed\n", checks, failed);
  return failed == 0 ? 0 : 1;
}
