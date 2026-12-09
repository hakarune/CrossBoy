// The controller mapping store's file format and its lookup rules.
//
// The store is what survives a power cycle: a mapping that silently fails to
// load costs a player every button they taught the pad, and on the device that
// failure looks like nothing at all. These are the rejections and fallbacks
// that keep a bad card from doing that, checked the way test_gameboy.cpp
// checks the settings file: freestanding, no card, no radio.

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#include "ControllerMap.h"
#include "ControllerStore.h"

using namespace gameboy;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    ++checks;                                                      \
    if (!(cond)) {                                                 \
      ++failures;                                                  \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
    }                                                              \
  } while (0)

ControllerMap mapWith(const GbInput input, const uint8_t bit) {
  ControllerMap m{};
  m.set(input, bit);
  return m;
}

void testRoundTripKeepsEveryField() {
  ControllerStore store;
  CHECK(store.remember("aa:bb:cc:dd:ee:01", "Stadia Controller", mapWith(GbInput::A, 0)));
  CHECK(store.remember("aa:bb:cc:dd:ee:02", "Xbox Wireless Controller",
                       mapWith(GbInput::Start, 11)));

  uint8_t bytes[ControllerStore::kFileBytes];
  store.pack(bytes);
  CHECK(bytes[4] == ControllerStore::kFormatVersion);
  CHECK(bytes[5] == 2);  // two records stored

  ControllerStore read;
  CHECK(ControllerStore::unpack(bytes, sizeof(bytes), read));
  CHECK(read.count() == 2);
  const ControllerEntry* first = read.find("aa:bb:cc:dd:ee:01");
  CHECK(first != nullptr);
  if (first != nullptr) {
    CHECK(std::string(first->name) == "Stadia Controller");
    CHECK(first->map.at(GbInput::A) == 0);
  }
  const ControllerEntry* second = read.find("aa:bb:cc:dd:ee:02");
  CHECK(second != nullptr);
  if (second != nullptr) {
    CHECK(std::string(second->name) == "Xbox Wireless Controller");
    CHECK(second->map.at(GbInput::Start) == 11);
  }
}

void testTruncatedFileIsRefusedWhole() {
  ControllerStore store;
  CHECK(store.remember("aa:bb:cc:dd:ee:01", "Stadia Controller", mapWith(GbInput::A, 0)));
  uint8_t bytes[ControllerStore::kFileBytes];
  store.pack(bytes);

  // Every prefix shorter than the records it claims must be refused, and the
  // caller's store left untouched -- the whole fallback is an empty store,
  // never half of one.
  for (size_t cut = 0; cut < ControllerStore::kHeaderBytes + ControllerStore::kRecordBytes; ++cut) {
    ControllerStore read;
    CHECK(!ControllerStore::unpack(bytes, cut, read));
    CHECK(read.count() == 0);
  }
}

void testBadMagicAndVersionAreRefused() {
  ControllerStore store;
  CHECK(store.remember("aa:bb:cc:dd:ee:01", "Pad", mapWith(GbInput::A, 0)));
  uint8_t bytes[ControllerStore::kFileBytes];
  store.pack(bytes);

  ControllerStore read;
  bytes[0] = 'X';
  CHECK(!ControllerStore::unpack(bytes, sizeof(bytes), read));
  bytes[0] = 'G';
  bytes[4] = static_cast<uint8_t>(ControllerStore::kFormatVersion + 1);
  CHECK(!ControllerStore::unpack(bytes, sizeof(bytes), read));
  // A future version claiming records the buffer does not hold is the same
  // truncation, whatever the version byte says.
  bytes[4] = static_cast<uint8_t>(ControllerStore::kFormatVersion - 1);
  CHECK(!ControllerStore::unpack(bytes, sizeof(bytes), read));
  bytes[4] = ControllerStore::kFormatVersion;
  bytes[5] = static_cast<uint8_t>(kMaxControllers + 1);
  CHECK(!ControllerStore::unpack(bytes, sizeof(bytes), read));
}

void testRememberReplacesButNeverEvicts() {
  ControllerStore store;
  for (size_t i = 0; i < ControllerStore::capacity(); ++i) {
    char addr[18];
    std::snprintf(addr, sizeof(addr), "aa:bb:cc:dd:ee:%02zu", i);
    CHECK(store.remember(addr, "Pad", mapWith(GbInput::A, static_cast<uint8_t>(i))));
  }
  CHECK(store.count() == ControllerStore::capacity());

  // The store is full of OTHER pads: the fifth remember must fail rather than
  // silently drop one, because which pad to forget is the player's decision.
  char fifth[18];
  std::snprintf(fifth, sizeof(fifth), "aa:bb:cc:dd:ee:%02zu", ControllerStore::capacity());
  CHECK(!store.remember(fifth, "Fifth", mapWith(GbInput::A, 0)));

  // Re-remembering a known pad replaces its mapping and keeps its name.
  CHECK(store.remember("aa:bb:cc:dd:ee:00", "Pad renamed", mapWith(GbInput::B, 3)));
  CHECK(store.count() == ControllerStore::capacity());
  const ControllerEntry* entry = store.find("aa:bb:cc:dd:ee:00");
  CHECK(entry != nullptr);
  if (entry != nullptr) {
    CHECK(std::string(entry->name) == "Pad renamed");
    CHECK(entry->map.at(GbInput::B) == 3);
    CHECK(!entry->map.mapped(GbInput::A));
  }
}

void testForget() {
  ControllerStore store;
  CHECK(store.remember("aa:bb:cc:dd:ee:01", "Pad", ControllerMap{}));
  CHECK(store.forget("aa:bb:cc:dd:ee:01"));
  CHECK(store.count() == 0);
  CHECK(!store.forget("aa:bb:cc:dd:ee:01"));  // nothing left to forget
  CHECK(store.find("aa:bb:cc:dd:ee:01") == nullptr);

  // The slot is reusable after a forget, and the file it writes reads back
  // without the blank record confusing anything.
  CHECK(store.remember("aa:bb:cc:dd:ee:02", "Next", mapWith(GbInput::A, 1)));
  uint8_t bytes[ControllerStore::kFileBytes];
  store.pack(bytes);
  CHECK(bytes[5] == 1);
  ControllerStore read;
  CHECK(ControllerStore::unpack(bytes, sizeof(bytes), read));
  CHECK(read.count() == 1);
  CHECK(read.find("aa:bb:cc:dd:ee:02") != nullptr);
}

void testForgetKeepsTheRemainingPadsReachable() {
  ControllerStore store;
  CHECK(store.remember("aa:bb:cc:dd:ee:01", "One", mapWith(GbInput::A, 0)));
  CHECK(store.remember("aa:bb:cc:dd:ee:02", "Two", mapWith(GbInput::B, 1)));

  // Forgetting the first of two must leave the second at index 0, not a blank
  // slot that auto-reconnect, the Controllers list and FORGET all read.
  CHECK(store.forget("aa:bb:cc:dd:ee:01"));
  CHECK(store.count() == 1);
  CHECK(std::string(store.at(0).addr) == "aa:bb:cc:dd:ee:02");
  CHECK(store.find("aa:bb:cc:dd:ee:02") == &store.at(0));

  // The freed slot is at the end, so a later remember does not create a hole.
  CHECK(store.remember("aa:bb:cc:dd:ee:03", "Three", mapWith(GbInput::Start, 2)));
  CHECK(store.count() == 2);
  CHECK(std::string(store.at(0).addr) == "aa:bb:cc:dd:ee:02");
  CHECK(std::string(store.at(1).addr) == "aa:bb:cc:dd:ee:03");
}

void testMapForFallsBackInOrder() {
  ControllerStore store;
  CHECK(store.remember("aa:bb:cc:dd:ee:01", "Stadia Controller", mapWith(GbInput::A, 7)));

  // A stored pad answers with its stored mapping, and says so.
  bool stored = false;
  const ControllerMap learned = store.mapFor("aa:bb:cc:dd:ee:01", "Stadia Controller", &stored);
  CHECK(stored);
  CHECK(learned.at(GbInput::A) == 7);

  // An unknown pad answers with its NAME's built-in default, and says so.
  stored = true;
  const ControllerMap stadia = store.mapFor("aa:bb:cc:dd:ee:99", "Stadia Controller", &stored);
  CHECK(!stored);
  CHECK(stadia.at(GbInput::A) == kStadiaA);
  const ControllerMap xbox = store.mapFor("aa:bb:cc:dd:ee:98", "Xbox Wireless Controller", nullptr);
  CHECK(xbox.at(GbInput::A) == kXboxA);

  // An unknown name still answers: the generic table, so the pad is playable
  // before the player has taught it anything.
  const ControllerMap generic = store.mapFor("aa:bb:cc:dd:ee:97", "Mystery Pad", nullptr);
  CHECK(generic.playable());
}

}  // namespace

int main() {
  testRoundTripKeepsEveryField();
  testTruncatedFileIsRefusedWhole();
  testBadMagicAndVersionAreRefused();
  testRememberReplacesButNeverEvicts();
  testForget();
  testForgetKeepsTheRemainingPadsReachable();
  testMapForFallsBackInOrder();
  std::printf("controller store: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
