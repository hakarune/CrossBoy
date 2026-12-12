#include "QuestReading.h"

#include "../readingstats/ReadingStatsCore.h"

namespace questreading {

bool Repository::begin() {
  close();
  utcOffset = readingstats::utcOffsetNow();
  open = cursor.open();
  return open;
}

ScanResult Repository::next(Record& record) {
  if (!open) return ScanResult::Finished;
  readingstats::Session session;
  const int got = cursor.next(session);
  if (got < 0) return ScanResult::Error;
  if (got == 0) return ScanResult::Finished;
  record = fromSession(session.day, session.start, session.seconds, session.book, session.finished, utcOffset);
  return ScanResult::Record;
}

void Repository::close() {
  cursor.close();
  open = false;
}

int today() {
  int32_t day = 0;
  return readingstats::localToday(day) ? static_cast<int>(day) : 0;
}

}  // namespace questreading
