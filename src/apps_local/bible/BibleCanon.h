#pragma once

// FORK CHANGE (CrossRetro): the shape of the Bible the reader navigates: 66
// books, their chapters, and the verses in each chapter, in the KJV
// versification most English SWORD modules use.
//
// A SWORD module stores its verses as one flat list per testament. Where a
// verse sits in that list is worked out from this table, which is why it has
// to be exact: one wrong count would shift every verse after it. The table was
// checked against the published totals (929 and 260 chapters, 23,145 and 7,957
// verses).
//
// Freestanding: no renderer, no storage.

#include <cstdint>

namespace bible {

constexpr int kBookCount = 66;
constexpr int kOldTestamentBooks = 39;
constexpr int kChapters = 1189;

struct Book {
  // The OSIS name SWORD uses, such as "1Sam".
  const char* osis;
  // The full name, in capitals for the header: "1 SAMUEL".
  const char* name;
  // A tile label of at most six characters: "1 SAM".
  const char* label;
  uint8_t chapters;
  // Where this book's first chapter is in the table of verse counts.
  uint16_t firstChapter;
};

extern const Book kBooks[kBookCount];

// 0 for the Old Testament, 1 for the New.
constexpr int testamentOf(const int book) { return book < kOldTestamentBooks ? 0 : 1; }

// Verses in `chapter` (from 1) of `book` (from 0), or 0 if there is no such
// chapter.
uint8_t versesIn(int book, int chapter);

// Where verse `verse` of `chapter` of `book` is in its testament's index.
//
// SWORD's index starts with two headings (the module's and the testament's);
// then each book has an introduction entry, and each chapter a heading entry
// before its verses. So Genesis 1:1, and Matthew 1:1, are entry 4. Verse 0 is
// the chapter's heading entry and chapter 0 the book's introduction.
uint32_t indexOf(int book, int chapter, int verse);

// The book with this OSIS name, or -1.
int findBook(const char* osis);

// A place in the Bible. Kept as numbers, so switching to another Bible opens
// the same place.
struct Place {
  uint8_t book = 42;  // John
  uint8_t chapter = 3;
  uint8_t verse = 16;
};

bool valid(const Place& place);

// The next and the previous chapter, across book boundaries. Return false at
// Revelation 22 and Genesis 1.
bool nextChapter(Place& place);
bool previousChapter(Place& place);

}  // namespace bible
