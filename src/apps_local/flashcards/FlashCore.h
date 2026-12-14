#pragma once

// Flashcards: everything that decides anything, freestanding C++17.
//
// Ported from CrossNext's Flashcards (MIT, see THIRD-PARTY-NOTICES.md). Their
// app imports Anki and CSV exports on the device and reviews them with the
// Study FSRS engine. This port keeps that idea and reuses CrossRetro's own Study
// code rather than copying it: an imported deck is written in Study's deck
// format (docs/apps/study-deck-format.md, version 3), read back with
// study::StudyDeck, and scheduled with study::Fsrs and study::Scheduler.
//
// No Arduino, no HalStorage, no heap here, so host-tests/flashcards can drive
// the CSV reader, the Anki face builder, the record encoders and the queue on
// a laptop. FlashcardsActivity owns the card and the screen.

#include <cstddef>
#include <cstdint>

#include "../study/StudyDeck.h"
#include "../study/StudyScheduler.h"

namespace flash {

// What a file on the card can be imported as, decided by its extension.
enum class SourceKind : uint8_t { None, AnkiPackage, AnkiDatabase, Text };
SourceKind sourceKind(const char* fileName);

// The deck's title from its file name: the extension goes and underscores
// become spaces, so "Spanish_verbs.apkg" lists as "Spanish verbs".
void titleFromFileName(const char* fileName, char* out, size_t capacity);

// A folder-safe name for the deck: lowercase ASCII letters and digits with
// single dashes. Never empty ("deck" when nothing survives), never longer than
// capacity - 1, which the caller keeps under FAT's limits.
void slugify(const char* title, char* out, size_t capacity);

// ---------------------------------------------------------------- CSV / TSV
//
// Anki's text export and any spreadsheet's CSV. Fed one byte at a time, so the
// importer can read the file in small blocks and yield between them. Quoted
// fields may hold separators, doubled quotes and newlines. The separator is
// the first tab, comma or semicolon seen outside quotes, unless a "#separator:"
// header line named one first or the caller fixed it (".tsv").
class CsvReader {
 public:
  CsvReader(char* buffer, size_t capacity) : buffer_(buffer), capacity_(capacity) {}
  void setSeparator(char separator) { separator_ = separator; }
  char separator() const { return separator_; }

  // True when `c` ended a row; the row is then available until the next feed.
  bool feed(char c);
  // Ends a final row with no trailing newline. True when there was one.
  bool finish();

  // The completed row's first two fields, NUL-terminated inside the buffer.
  // False for a row to skip: a comment or "#" header, a header row naming
  // front/back or question/answer, a blank line, fewer than two fields, an
  // unterminated quote or a row longer than the buffer.
  bool row(const char*& front, const char*& back);

 private:
  enum class State : uint8_t { Field, Quoted, QuoteEnd };
  char* buffer_;
  size_t capacity_;
  size_t at_ = 0;
  char separator_ = 0;
  State state_ = State::Field;
  int fields_ = 1;
  bool any_ = false;
  bool tooLong_ = false;
  bool brokenQuote_ = false;
  bool ready_ = false;
  void put(char c);
  void reset();
};

// ---------------------------------------------------------------- card text
//
// Anki fields are HTML. plainText() reduces one to what an e-ink card can show:
// tags become line breaks or nothing, entities become UTF-8, [sound:] tags go,
// and simple TeX becomes readable ASCII. False when the result would not fit.
bool plainText(const char* html, char* out, size_t capacity);

// One cloze card's face: `ordinal` (1-based) is the hole this card asks for.
// The question shows that hole as [...] (or [hint]) and fills the others; the
// answer fills them all.
bool clozeFace(const char* source, unsigned ordinal, bool reveal, char* out, size_t capacity);

// An Anki note's fields (0x1F separated, as notes.flds stores them) turned into
// one card's two faces. `ordinal` is cards.ord: 0 is the forward card, 1 the
// reverse of a "Basic (and reversed)" note, and for cloze the hole number - 1.
// `scratch` holds intermediate text. False means skip this card: an image
// occlusion note, a face with nothing left once the HTML is gone, or text that
// does not fit.
bool ankiFaces(char* fields, int64_t ordinal, char* front, char* back, size_t faceCapacity, char* scratch,
               size_t scratchCapacity);

// ---------------------------------------------------------------- deck files
//
// The note record study::StudyDeck::loadNote reads: eight length-prefixed
// fields with the question in Headword, the answer in Meaning, and the two
// emphasis bytes Sentence always ends with. A face too long for
// study::kMaxNoteBytes is shortened at a UTF-8 boundary and ends in "...",
// rather than the card being dropped. Returns the record's length.
size_t encodeNote(const char* front, const char* back, uint8_t* out, size_t capacity, bool* shortened = nullptr);

// meta.dat: Anki's defaults (FSRS-5 default weights, 90% retention, 20 new and
// 200 reviews a day, 1m 10m learning and 10m relearning steps) and the title.
inline constexpr size_t kMetaHeaderBytes = 164;
size_t encodeMeta(const char* title, int64_t nowEpochSeconds, uint8_t* out, size_t capacity);

// deck.dat's 16-byte header for `count` notes.
inline constexpr size_t kDeckHeaderBytes = 16;
void encodeDeckHeader(uint32_t count, uint8_t out[kDeckHeaderBytes]);

// One new card's 32-byte cards.dat record.
void encodeNewCard(int64_t id, uint8_t out[study::kCardRecordSize]);

// ---------------------------------------------------------------- the day
//
// What today has already used of the deck's daily limits, kept beside the deck
// in today.dat (12 bytes). A new day reads as nothing used.
struct DayCounts {
  int32_t day = -1;
  int32_t newDone = 0;
  int32_t reviewsDone = 0;
};
inline constexpr size_t kDayCountsBytes = 12;
void encodeDayCounts(const DayCounts& counts, uint8_t out[kDayCountsBytes]);
DayCounts decodeDayCounts(const uint8_t* bytes, size_t length, int today);

// Minutes since `today` began, for learning steps.
int minuteOfDay(const study::DeckMeta& meta, int64_t nowEpochSeconds, int today);

// ---------------------------------------------------------------- the queue
//
// Reviews first, then new cards, both within the day's remaining allowance,
// and cards inside a learning step come back in the same session.
inline constexpr int kMaxQueue = 256;
inline constexpr int kMaxLearning = 32;

struct Counts {
  int due = 0;    // due today, capped by what is left of the review limit
  int fresh = 0;  // new cards on offer today, capped the same way
  int total = 0;  // every card in the deck
};

struct Queue {
  int32_t cards[kMaxQueue] = {};
  int count = 0;
  int position = 0;
  struct Learning {
    int32_t index = -1;
    int32_t dueDay = 0;
    int32_t dueMinute = 0;
  };
  Learning learning[kMaxLearning] = {};
  int learningCount = 0;

  int remaining() const { return count - position + learningCount; }
};

// A deck's scheduling records, as the queue reads them. The activity supplies
// one over cards.dat; the tests supply one over an array.
class CardSource {
 public:
  virtual ~CardSource() = default;
  virtual int count() const = 0;
  virtual bool load(int index, study::CardState& out) = 0;
};

Counts buildQueue(CardSource& cards, const study::DeckMeta& meta, const DayCounts& used, int today, int minute,
                  Queue& queue);

// The next card to show, or -1 when the session is over. A learning card
// whose step has elapsed comes first; with the main queue empty, the learning
// card due soonest comes next rather than making the reader wait out a timer.
int takeNext(Queue& queue, int today, int minute);

// After an answer: a card that is still inside a step comes back.
void requeue(Queue& queue, int index, const study::Outcome& outcome);

}  // namespace flash
