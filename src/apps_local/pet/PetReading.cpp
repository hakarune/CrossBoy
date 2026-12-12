// Device half of PetReading.h: the card cursor and the trusted clock.
#include "PetReading.h"

#include <new>

#include "../readingstats/ReadingStatsCore.h"
#include "../readingstats/ReadingStatsLog.h"

namespace petreading {

struct Repository::Impl {
  readingstats::SessionCursor cursor;
};

Repository::Repository() = default;
Repository::~Repository() { close(); }

bool Repository::begin(bool, uint8_t*, uint32_t) {
  close();
  damaged = false;
  impl = new (std::nothrow) Impl();
  if (!impl) return false;
  offset = readingstats::utcOffsetNow();
  // No file yet is an empty history, which is a successful scan.
  empty = !impl->cursor.open();
  return true;
}

ScanResult Repository::next(Record& record) {
  if (!impl || empty) return ScanResult::Finished;
  readingstats::Session session;
  const int got = impl->cursor.next(session);
  if (got < 0) return ScanResult::Error;
  if (got == 0) {
    // A record that failed its CRC is skipped, as the stats screen skips it.
    // It is not reported as damage: PET would refuse to load over one bad
    // record, and its own check (total below what was already earned) still
    // catches a history that really went backwards.
    return ScanResult::Finished;
  }
  record = fromSession(session.day, session.start, session.seconds, offset);
  return ScanResult::Record;
}

void Repository::close() {
  delete impl;
  impl = nullptr;
}

int today() {
  int32_t day = 0;
  return readingstats::localToday(day) ? int(day) : 0;
}

}  // namespace petreading
