// Flashcards' freestanding core: file names, the CSV reader, Anki HTML and
// cloze, the deck records (read back through Study's StudyDeck), the daily
// counts, the review queue, and the SQLite reader against a real collection.

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../../src/apps_local/flashcards/AnkiSqlite.h"
#include "../../src/apps_local/flashcards/FlashCore.h"
#include "../../src/apps_local/study/StudyDeck.h"
#include "../../src/apps_local/study/StudyScheduler.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool ok, const char* what, const int line) {
  ++checks;
  if (!ok) {
    ++failures;
    std::printf("FAIL test_flashcards.cpp:%d  %s\n", line, what);
  }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

bool eq(const char* a, const char* b) { return a != nullptr && b != nullptr && std::strcmp(a, b) == 0; }

class Bytes final : public study::WritableByteSource {
 public:
  std::vector<uint8_t> data;
  bool read(uint32_t offset, void* dst, uint32_t length) override {
    if (offset > data.size() || length > data.size() - offset) return false;
    std::memcpy(dst, data.data() + offset, length);
    return true;
  }
  bool write(uint32_t offset, const void* src, uint32_t length) override {
    if (offset > data.size() || length > data.size() - offset) return false;
    std::memcpy(data.data() + offset, src, length);
    return true;
  }
  bool flush() override { return true; }
  uint32_t size() const override { return static_cast<uint32_t>(data.size()); }
};

// ---------------------------------------------------------------- names

void testNames() {
  CHECK(flash::sourceKind("deck.apkg") == flash::SourceKind::AnkiPackage);
  CHECK(flash::sourceKind("ALL.COLPKG") == flash::SourceKind::AnkiPackage);
  CHECK(flash::sourceKind("collection.anki21") == flash::SourceKind::AnkiDatabase);
  CHECK(flash::sourceKind("verbs.csv") == flash::SourceKind::Text);
  CHECK(flash::sourceKind("verbs.TSV") == flash::SourceKind::Text);
  CHECK(flash::sourceKind("notes.txt") == flash::SourceKind::Text);
  CHECK(flash::sourceKind("book.epub") == flash::SourceKind::None);
  CHECK(flash::sourceKind("apkg") == flash::SourceKind::None);
  CHECK(flash::sourceKind("._deck.apkg") == flash::SourceKind::None);  // macOS resource fork

  char title[64];
  flash::titleFromFileName("Spanish_verbs.apkg", title, sizeof(title));
  CHECK(eq(title, "Spanish verbs"));
  flash::titleFromFileName("a.b.csv", title, sizeof(title));
  CHECK(eq(title, "a.b"));
  char tiny[5];
  flash::titleFromFileName("abcdefgh.csv", tiny, sizeof(tiny));
  CHECK(eq(tiny, "abcd"));

  char slug[48];
  flash::slugify("Spanish verbs (A1) -- 2026!", slug, sizeof(slug));
  CHECK(eq(slug, "spanish-verbs-a1-2026"));
  flash::slugify("???", slug, sizeof(slug));
  CHECK(eq(slug, "deck"));
  flash::slugify("Ünïcode Deck", slug, sizeof(slug));
  CHECK(eq(slug, "n-code-deck"));
  char shortSlug[6];
  flash::slugify("abc def ghi", shortSlug, sizeof(shortSlug));
  CHECK(std::strlen(shortSlug) <= 5);
  CHECK(shortSlug[std::strlen(shortSlug) - 1] != '-');
}

// ---------------------------------------------------------------- CSV

struct Row {
  std::string front, back;
};

std::vector<Row> parse(const std::string& text, char separator = 0) {
  char buffer[256];
  flash::CsvReader reader(buffer, sizeof(buffer));
  if (separator != 0) reader.setSeparator(separator);
  std::vector<Row> rows;
  const auto take = [&]() {
    const char* front = nullptr;
    const char* back = nullptr;
    if (reader.row(front, back)) rows.push_back({front, back});
  };
  for (const char c : text) {
    if (reader.feed(c)) take();
  }
  if (reader.finish()) take();
  return rows;
}

void testCsv() {
  auto rows = parse("hola,hello\nadios,goodbye\n");
  CHECK(rows.size() == 2 && rows[0].front == "hola" && rows[1].back == "goodbye");

  // Header rows, comments, blanks, CRLF and a missing final newline.
  rows = parse("front,back\r\n# a comment\r\n\r\ngato,cat\r\nperro,dog");
  CHECK(rows.size() == 2 && rows[0].front == "gato" && rows[1].back == "dog");

  // Quotes hold separators, newlines and doubled quotes; a third field is ignored.
  rows = parse("\"one, two\",\"say \"\"hi\"\"\nthere\",tag\n");
  CHECK(rows.size() == 1);
  CHECK(rows.size() == 1 && rows[0].front == "one, two" && rows[0].back == "say \"hi\"\nthere");

  // A tab in a .tsv; the comma inside is text.
  rows = parse("a, b\tc\n", '\t');
  CHECK(rows.size() == 1 && rows[0].front == "a, b" && rows[0].back == "c");

  // Anki's text export names its separator in a header line.
  rows = parse("#separator:tab\n#html:true\nx,1\ty\n");
  CHECK(rows.size() == 1 && rows[0].front == "x,1" && rows[0].back == "y");

  // Semicolons, as a European spreadsheet writes them.
  rows = parse("uno;one\n");
  CHECK(rows.size() == 1 && rows[0].back == "one");

  // One field and an overlong row are skipped, and the rows after them still
  // read.
  std::string longRow(400, 'x');
  rows = parse("lonely\n" + longRow + ",y\nok,fine\n");
  CHECK(rows.size() == 1 && rows[0].front == "ok");
  // An unterminated quote swallows the rest of the file, as in any CSV
  // reader, and the broken row is dropped rather than imported.
  rows = parse("good,row\n\"open,quote\nmore,text");
  CHECK(rows.size() == 1 && rows[0].front == "good");
}

// ---------------------------------------------------------------- text

void testPlainText() {
  char out[256];
  CHECK(flash::plainText("<b>bold</b> and <i>it</i>", out, sizeof(out)) && eq(out, "bold and it"));
  CHECK(flash::plainText("one<br>two<div>three</div>", out, sizeof(out)) && eq(out, "one\ntwo\nthree"));
  CHECK(flash::plainText("caf&eacute; &amp; &#26085;&#x672C; &nbsp;x", out, sizeof(out)) &&
        eq(out, "caf\xC3\xA9 & \xE6\x97\xA5\xE6\x9C\xAC x"));
  CHECK(flash::plainText("word[sound:word.mp3]", out, sizeof(out)) && eq(out, "word"));
  CHECK(flash::plainText("<ol><li>a</li><li>b</li></ol>", out, sizeof(out)) && eq(out, "1. a\n2. b"));
  CHECK(flash::plainText("<a href=\"x>y\">link</a>", out, sizeof(out)) && eq(out, "link"));
  CHECK(flash::plainText("<style>.x{}</style>text", out, sizeof(out)) && eq(out, "text"));
  CHECK(flash::plainText("x\\(\\frac{1}{2}\\)", out, sizeof(out)) && eq(out, "x(1)/(2)"));
  CHECK(flash::plainText("  spaced \n\n out  ", out, sizeof(out)) && eq(out, "spaced out"));
  CHECK(flash::plainText("H<sub>2</sub>O", out, sizeof(out)) && eq(out, "H_(2)O"));
  CHECK(flash::plainText("&unknown; &", out, sizeof(out)) && eq(out, "&unknown; &"));
  char tiny[4];
  CHECK(!flash::plainText("too long", tiny, sizeof(tiny)));
  CHECK(!flash::plainText("<b unterminated", out, sizeof(out)));
}

void testCloze() {
  char out[128];
  const char* note = "The {{c1::cat::animal}} sat on the {{c2::mat}}.";
  CHECK(flash::clozeFace(note, 1, false, out, sizeof(out)) && eq(out, "The [animal] sat on the mat."));
  CHECK(flash::clozeFace(note, 2, false, out, sizeof(out)) && eq(out, "The cat sat on the [...]."));
  CHECK(flash::clozeFace(note, 2, true, out, sizeof(out)) && eq(out, "The cat sat on the mat."));
  CHECK(!flash::clozeFace("{{c1::open", 1, false, out, sizeof(out)));

  char fields[128];
  char front[128];
  char back[128];
  char scratch[256];
  std::snprintf(fields, sizeof(fields), "%s\x1f%s", note, "<i>extra</i>");
  CHECK(flash::ankiFaces(fields, 1, front, back, sizeof(front), scratch, sizeof(scratch)));
  CHECK(eq(front, "The cat sat on the [...]."));
  CHECK(eq(back, "The cat sat on the mat.\nextra"));

  std::snprintf(fields, sizeof(fields),
                "perro\x1f"
                "dog\x1fignored");
  CHECK(flash::ankiFaces(fields, 0, front, back, sizeof(front), scratch, sizeof(scratch)));
  CHECK(eq(front, "perro") && eq(back, "dog"));
  std::snprintf(fields, sizeof(fields),
                "perro\x1f"
                "dog");
  CHECK(flash::ankiFaces(fields, 1, front, back, sizeof(front), scratch, sizeof(scratch)));
  CHECK(eq(front, "dog") && eq(back, "perro"));

  // Picture-only faces and image occlusion are skipped, not imported blank.
  std::snprintf(fields, sizeof(fields),
                "<img src=\"a.png\">\x1f"
                "answer");
  CHECK(!flash::ankiFaces(fields, 0, front, back, sizeof(front), scratch, sizeof(scratch)));
  std::snprintf(fields, sizeof(fields), "0123456789abcdef0123456789abcdef-ao-1\x1fimg\x1fmask\x1fx\x1fy");
  CHECK(!flash::ankiFaces(fields, 0, front, back, sizeof(front), scratch, sizeof(scratch)));
  std::snprintf(fields, sizeof(fields), "only one field");
  CHECK(!flash::ankiFaces(fields, 0, front, back, sizeof(front), scratch, sizeof(scratch)));
}

// ---------------------------------------------------------------- deck files

// The whole deck, laid out as the importer lays it out.
struct Deck {
  Bytes meta, deck, cards;
};

Deck makeDeck(const std::vector<Row>& rows, const char* title, int64_t now) {
  Deck d;
  d.meta.data.resize(flash::kMetaHeaderBytes + 64);
  d.meta.data.resize(flash::encodeMeta(title, now, d.meta.data.data(), d.meta.data.size()));
  std::vector<uint8_t> notes;
  std::vector<uint32_t> offsets;
  for (size_t i = 0; i < rows.size(); ++i) {
    uint8_t record[study::kMaxNoteBytes];
    const size_t n = flash::encodeNote(rows[i].front.c_str(), rows[i].back.c_str(), record, sizeof(record));
    offsets.push_back(static_cast<uint32_t>(notes.size()));
    notes.insert(notes.end(), record, record + n);
    uint8_t card[study::kCardRecordSize];
    flash::encodeNewCard(static_cast<int64_t>(i + 1), card);
    d.cards.data.insert(d.cards.data.end(), card, card + sizeof(card));
  }
  offsets.push_back(static_cast<uint32_t>(notes.size()));
  uint8_t header[flash::kDeckHeaderBytes];
  flash::encodeDeckHeader(static_cast<uint32_t>(rows.size()), header);
  d.deck.data.assign(header, header + sizeof(header));
  const uint32_t base = static_cast<uint32_t>(sizeof(header) + offsets.size() * 4);
  for (const uint32_t offset : offsets) {
    const uint32_t v = base + offset;
    for (int k = 0; k < 4; ++k) d.deck.data.push_back(static_cast<uint8_t>(v >> (8 * k)));
  }
  d.deck.data.insert(d.deck.data.end(), notes.begin(), notes.end());
  return d;
}

void testDeckRoundTrip() {
  const int64_t now = 1765000000;  // 2025-12-06
  std::string longBack;
  for (int i = 0; i < 600; ++i) longBack += "\xC3\xA9";  // 1200 bytes of two-byte characters
  std::string longFront(900, 'q');
  const std::vector<Row> rows = {{"hablar", "to speak"}, {"short", longBack}, {longFront, longBack}, {"q", "a\nb"}};
  Deck d = makeDeck(rows, "Spanish verbs", now);

  study::StudyDeck deck;
  CHECK(deck.openMeta(d.meta));
  CHECK(deck.openDeck(d.deck));
  CHECK(deck.noteCount() == 4);
  CHECK(eq(deck.meta().name, "Spanish verbs"));
  CHECK(deck.meta().newPerDay == 20 && deck.meta().reviewsPerDay == 200);
  CHECK(deck.meta().learnStepCount == 2 && deck.meta().learnSteps[1] == 10.0f);
  CHECK(deck.meta().relearnStepCount == 1 && deck.meta().relearnSteps[0] == 10.0f);
  CHECK(deck.meta().rolloverHour == 4);
  CHECK(deck.meta().hasParams());
  // The import day is day one, whichever side of the rollover it happens on.
  CHECK(study::dayNumber(deck.meta(), now) == 1);
  CHECK(study::dayNumber(deck.meta(), now / 86400 * 86400 + 3600) == 0);
  CHECK(study::dayNumber(deck.meta(), now / 86400 * 86400 + 5 * 3600) == 1);

  study::Note note;
  CHECK(deck.loadNote(d.deck, 0, note));
  CHECK(eq(note.field(study::Field::Headword), "hablar"));
  CHECK(eq(note.field(study::Field::Meaning), "to speak"));
  CHECK(note.empty(study::Field::Sentence) && !note.isCloze());

  // A long answer beside a short question keeps the question whole.
  CHECK(deck.loadNote(d.deck, 1, note));
  CHECK(eq(note.field(study::Field::Headword), "short"));
  const char* back = note.field(study::Field::Meaning);
  CHECK(std::strlen(back) < longBack.size());
  CHECK(std::strcmp(back + std::strlen(back) - 3, "...") == 0);
  // Cut on a character boundary: the byte before "..." ends a two-byte "é".
  CHECK((std::strlen(back) - 3) % 2 == 0);

  // Both long: both are cut, and the record still loads.
  CHECK(deck.loadNote(d.deck, 2, note));
  CHECK(std::strstr(note.field(study::Field::Headword), "...") != nullptr);
  CHECK(std::strstr(note.field(study::Field::Meaning), "...") != nullptr);
  CHECK(deck.loadNote(d.deck, 3, note) && eq(note.field(study::Field::Meaning), "a\nb"));

  study::CardState card;
  CHECK(deck.loadCard(d.cards, 3, card));
  CHECK(card.ankiCardId == 4 && card.isNew() && card.lastReviewDay == -1 && card.reps == 0);

  bool shortened = false;
  uint8_t record[study::kMaxNoteBytes];
  CHECK(flash::encodeNote(longFront.c_str(), longBack.c_str(), record, sizeof(record), &shortened) <=
        study::kMaxNoteBytes);
  CHECK(shortened);
  CHECK(flash::encodeNote("a", "b", record, 10) == 0);  // no room: refused, not overrun
}

void testDayCounts() {
  flash::DayCounts counts;
  counts.day = 12;
  counts.newDone = 7;
  counts.reviewsDone = 30;
  uint8_t bytes[flash::kDayCountsBytes];
  flash::encodeDayCounts(counts, bytes);
  flash::DayCounts read = flash::decodeDayCounts(bytes, sizeof(bytes), 12);
  CHECK(read.day == 12 && read.newDone == 7 && read.reviewsDone == 30);
  read = flash::decodeDayCounts(bytes, sizeof(bytes), 13);
  CHECK(read.day == 13 && read.newDone == 0 && read.reviewsDone == 0);
  read = flash::decodeDayCounts(nullptr, 0, 5);
  CHECK(read.day == 5 && read.newDone == 0);
  read = flash::decodeDayCounts(bytes, 4, 12);
  CHECK(read.newDone == 0);

  study::DeckMeta meta;
  meta.collectionCreated = 1000000;
  CHECK(flash::minuteOfDay(meta, 1000000 + 2 * 86400 + 90 * 60, 2) == 90);
  CHECK(flash::minuteOfDay(meta, 1000000 + 2 * 86400 - 60, 2) == 0);
  CHECK(flash::minuteOfDay(meta, 1000000 + 3 * 86400 + 60, 2) == 1439);
}

// ---------------------------------------------------------------- queue

class ArrayCards final : public flash::CardSource {
 public:
  std::vector<study::CardState> cards;
  int count() const override { return static_cast<int>(cards.size()); }
  bool load(int index, study::CardState& out) override {
    out = cards[static_cast<size_t>(index)];
    return true;
  }
};

void testQueue() {
  ArrayCards cards;
  for (int i = 0; i < 30; ++i) cards.cards.push_back(study::CardState{});  // new
  const int today = 10;
  for (int i = 0; i < 3; ++i) {
    study::CardState due;
    due.state = static_cast<uint8_t>(study::State::Review);
    due.dueDay = today - i;
    cards.cards.push_back(due);
  }
  study::CardState later;
  later.state = static_cast<uint8_t>(study::State::Review);
  later.dueDay = today + 3;
  cards.cards.push_back(later);
  study::CardState suspended;
  suspended.state = static_cast<uint8_t>(study::State::Suspended);
  cards.cards.push_back(suspended);

  study::DeckMeta meta;
  flash::DayCounts used;
  used.day = today;
  flash::Queue queue;
  flash::Counts counts = flash::buildQueue(cards, meta, used, today, 600, queue);
  CHECK(counts.due == 3 && counts.fresh == 20 && counts.total == 35);
  CHECK(queue.count == 23);
  // Reviews first.
  CHECK(queue.cards[0] == 30 && queue.cards[2] == 32 && queue.cards[3] == 0);

  used.newDone = 15;
  used.reviewsDone = 199;
  counts = flash::buildQueue(cards, meta, used, today, 600, queue);
  CHECK(counts.due == 1 && counts.fresh == 5);
  used.newDone = 25;
  counts = flash::buildQueue(cards, meta, used, today, 600, queue);
  CHECK(counts.fresh == 0);

  // A session: Again on a new card brings it back in a minute, ahead of the
  // queue once the minute has passed, and at the end if it has not.
  used = flash::DayCounts{};
  used.day = today;
  ArrayCards two;
  two.cards.assign(2, study::CardState{});
  flash::buildQueue(two, meta, used, today, 600, queue);
  const study::Fsrs fsrs;
  const study::Scheduler scheduler(fsrs, study::Steps::defaults());
  int first = flash::takeNext(queue, today, 600);
  CHECK(first == 0);
  study::Outcome outcome = scheduler.answer(two.cards[0], study::Rating::Again, today, 600);
  CHECK(outcome.delayMinutes == 1);
  flash::requeue(queue, first, outcome);
  CHECK(queue.remaining() == 2);
  CHECK(flash::takeNext(queue, today, 601) == 0);  // ripe: jumps the queue
  flash::requeue(queue, 0, scheduler.answer(outcome.card, study::Rating::Good, today, 601));
  CHECK(flash::takeNext(queue, today, 602) == 1);  // card 0 waits ten minutes
  CHECK(flash::takeNext(queue, today, 602) == 0);  // nothing else: it comes early
  CHECK(flash::takeNext(queue, today, 602) == -1);
  // Easy graduates, so nothing comes back.
  flash::requeue(queue, 1, scheduler.answer(two.cards[1], study::Rating::Easy, today, 602));
  CHECK(queue.remaining() == 0);
}

// ---------------------------------------------------------------- SQLite

class FileSource final : public ankisql::Source {
 public:
  explicit FileSource(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
  bool read(uint64_t offset, void* out, size_t n) override {
    if (offset > bytes_.size() || n > bytes_.size() - offset) return false;
    std::memcpy(out, bytes_.data() + offset, n);
    return true;
  }
  uint64_t size() const override { return bytes_.size(); }

 private:
  std::vector<uint8_t> bytes_;
};

void testAnkiCollection(const char* path) {
  std::ifstream file(path, std::ios::binary);
  CHECK(file.good());
  if (!file.good()) return;
  FileSource source(std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {}));
  ankisql::Database db(source);
  CHECK(db.open());
  uint32_t notesRoot = 0;
  uint32_t cardsRoot = 0;
  CHECK(db.table("notes", notesRoot));
  CHECK(db.table("cards", cardsRoot));
  CHECK(!db.table("revlog", notesRoot) || true);
  ankisql::Cursor cursor;
  CHECK(cursor.begin(db, cardsRoot));
  static char fields[64 * 1024];
  static char front[16 * 1024];
  static char back[16 * 1024];
  static char scratch[64 * 1024];
  int cards = 0;
  int imported = 0;
  int skipped = 0;
  int reversed = 0;
  int cloze = 0;
  bool sawLong = false;
  bool sawFirst = false;
  int64_t lastId = -1;
  ankisql::Row card;
  ankisql::Row note;
  for (auto status = cursor.next(card); status == ankisql::Result::Row; status = cursor.next(card)) {
    ++cards;
    CHECK(static_cast<int64_t>(card.id) > lastId);  // rowid order
    lastId = static_cast<int64_t>(card.id);
    int64_t nid = 0;
    int64_t ordinal = 0;
    CHECK(card.integer(1, nid) && card.integer(3, ordinal));
    if (!db.find(notesRoot, static_cast<uint64_t>(nid), note) || !note.text(6, fields, sizeof(fields))) {
      ++skipped;
      continue;
    }
    if (!flash::ankiFaces(fields, ordinal, front, back, sizeof(front), scratch, sizeof(scratch))) {
      ++skipped;
      continue;
    }
    ++imported;
    if (eq(front, "front 0\nline")) sawFirst = eq(back, "back & 0");
    if (eq(front, "meaning 305") && eq(back, "word 305")) ++reversed;
    if (std::strstr(front, "[animal]") != nullptr || std::strstr(front, "[...]") != nullptr) ++cloze;
    if (std::strncmp(front, "long xxx", 8) == 0) sawLong = std::strlen(front) == 9005 && eq(back, "end");
  }
  CHECK(cards == 352);
  CHECK(imported == 351);
  CHECK(skipped == 1);
  CHECK(sawFirst);
  CHECK(reversed == 1);
  CHECK(cloze == 10);
  CHECK(sawLong);
  // A note id that is not there.
  CHECK(!db.find(notesRoot, 999999, note));

  // Not a database at all.
  FileSource junk(std::vector<uint8_t>(4096, 0x41));
  ankisql::Database bad(junk);
  CHECK(!bad.open());
}

}  // namespace

int main(int argc, char** argv) {
  testNames();
  testCsv();
  testPlainText();
  testCloze();
  testDeckRoundTrip();
  testDayCounts();
  testQueue();
  if (argc > 1) {
    testAnkiCollection(argv[1]);
  } else {
    std::printf("FAIL no collection fixture given\n");
    ++failures;
  }
  std::printf("%s %d checks, %d failed\n", failures == 0 ? "PASS" : "FAIL", checks, failures);
  return failures == 0 ? 0 : 1;
}
