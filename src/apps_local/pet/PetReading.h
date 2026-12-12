#pragma once

// PET's view of reading time. CrossNext's PET walked that fork's own session
// journal; CrossBoy already has one writer for reading time (the reader hands
// every session to readingstats::recordSession, which appends it to
// /.crosspoint/reading-sessions.dat). This adapter reads those records through
// readingstats::SessionCursor, oldest first, and presents them in the shape the
// PET code was written against, so the game logic is unchanged and no second
// hook goes into the reader.
//
// The day helpers are freestanding (host-tests/pet compiles them); only
// Repository and today() touch the card and the clock.

#include <cstddef>
#include <cstdint>

namespace petreading {

constexpr int kHistoryDays = 730;
// Size of one source record: PET keeps a read-ahead buffer of eight of them.
constexpr size_t kRecordBytes = 24;

enum class RecordKind : uint8_t { Session, Completion, Reopen };
enum class ScanResult { More, Record, Finished, Error };

struct Date {
  int year = 0, month = 0, day = 0;
};
// Days since 1970-01-01, the numbering CrossBoy's records already use.
int dayIndex(Date date);
Date dateFromDay(int day);
int weekday(int day);  // 0 = Sunday
int weekStart(int day, bool sunday);

struct BookTimes {
  int64_t lastEpoch = 0;
};
struct Record {
  BookTimes book;
  int64_t epoch = 0;
  uint32_t seconds = 0;
  int localDay = 0;
  uint32_t secondOfDay = 0;
  RecordKind kind = RecordKind::Session;
};

// Seconds of reading per local day for the last kHistoryDays days, plus the
// running total since the first record.
struct Summary {
  uint64_t seconds = 0;
  uint32_t dailySeconds[kHistoryDays]{};
  int anchorDay = 0;
  void add(const Record& record);
  uint32_t onDay(int day) const;
};

// One reading session in CrossBoy's record as a PET Record. `utcOffset` is the
// zone used to recover the local second of day the session started at.
Record fromSession(int32_t day, uint32_t start, uint32_t seconds, int32_t utcOffset);

class Repository {
 public:
  Repository();
  ~Repository();
  Repository(const Repository&) = delete;
  Repository& operator=(const Repository&) = delete;
  // `reverse` and the read-ahead buffer are accepted for the original call
  // sites; the cursor always reads oldest first in record-sized reads.
  bool begin(bool reverse = false, uint8_t* readAhead = nullptr, uint32_t readAheadBytes = 0);
  ScanResult next(Record& record);
  void close();
  bool hadDamage() const { return damaged; }

 private:
  struct Impl;
  Impl* impl = nullptr;
  int32_t offset = 0;
  bool damaged = false, empty = false;
};

// Today's local day, or 0 while the clock is not trusted.
int today();

}  // namespace petreading
