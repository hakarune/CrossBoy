#pragma once

// Where Reading Quest's minutes come from on the device: CrossRetro's own
// /.crosspoint/reading-sessions.dat, written by the reader's one Reading Stats
// call and walked here with readingstats::SessionCursor. The Quest adds no
// hook of its own into the reader.
//
// Repository keeps the begin / next / close shape CrossNext's journal scanner
// had, so ReadingQuestActivity's loading loop is CrossNext's.

#include "../readingstats/ReadingStatsLog.h"
#include "QuestReadingCore.h"

namespace questreading {

enum class ScanResult { More, Record, Finished, Error };

class Repository {
 public:
  // False with no session file, which is an empty history: next() then says
  // Finished straight away.
  bool begin();
  ScanResult next(Record& record);
  void close();

 private:
  readingstats::SessionCursor cursor;
  int32_t utcOffset = 0;
  bool open = false;
};

// Today's local day under the reader's clock, or 0 while the clock is not
// trusted (CrossNext's today() also answers 0 then).
int today();

}  // namespace questreading
