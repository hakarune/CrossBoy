// FORK CHANGE (CrossRetro): the Bible reader's core, on a laptop. The modules
// read here are written by the test itself, with made-up verse text, in each of
// the four layouts the reader supports.

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "BibleCanon.h"
#include "BibleModule.h"
#include "BibleText.h"
#include "miniz.h"

using namespace bible;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

// --- the canon --------------------------------------------------------------

void testTheTableAddsUp() {
  int chapters = 0;
  int verses[2] = {0, 0};
  int chaptersIn[2] = {0, 0};
  for (int bk = 0; bk < kBookCount; ++bk) {
    for (int c = 1; c <= kBooks[bk].chapters; ++c) {
      CHECK(versesIn(bk, c) > 0);
      verses[testamentOf(bk)] += versesIn(bk, c);
      ++chaptersIn[testamentOf(bk)];
      ++chapters;
    }
    CHECK(versesIn(bk, 0) == 0);
    CHECK(versesIn(bk, kBooks[bk].chapters + 1) == 0);
    CHECK(std::strlen(kBooks[bk].label) <= 6);
  }
  CHECK(chapters == kChapters);
  CHECK(chaptersIn[0] == 929 && chaptersIn[1] == 260);
  CHECK(verses[0] == 23145 && verses[1] == 7957);
  // Some well-known ones.
  CHECK(versesIn(findBook("Ps"), 119) == 176);
  CHECK(versesIn(findBook("Ps"), 117) == 2);
  CHECK(versesIn(findBook("John"), 3) == 36);
  CHECK(versesIn(findBook("Gen"), 1) == 31);
  CHECK(versesIn(findBook("Rev"), 22) == 21);
  CHECK(versesIn(findBook("3John"), 1) == 14);
  CHECK(kBooks[findBook("Matt")].chapters == 28);
  CHECK(findBook("Matt") == kOldTestamentBooks);
  CHECK(findBook("Nope") == -1);
}

void testTheIndexMatchesSword() {
  const int gen = findBook("Gen");
  const int exod = findBook("Exod");
  const int matt = findBook("Matt");
  const int rev = findBook("Rev");
  // Module heading 0, testament heading 1, Genesis intro 2, chapter 1 heading 3.
  CHECK(indexOf(gen, 1, 1) == 4);
  CHECK(indexOf(gen, 1, 0) == 3);
  CHECK(indexOf(gen, 0, 0) == 2);
  CHECK(indexOf(gen, 2, 1) == 36);
  CHECK(indexOf(exod, 1, 1) == 1588);
  CHECK(indexOf(matt, 1, 1) == 4);
  // The last entry of the New Testament: 2 headings, 27 intros, 260 chapter
  // headings and 7,957 verses.
  CHECK(indexOf(rev, 22, 21) == 2 + 27 + 260 + 7957 - 1);
  // And of the Old.
  CHECK(indexOf(findBook("Mal"), 4, 6) == 2 + 39 + 929 + 23145 - 1);
}

void testPlacesStepAcrossBooks() {
  Place p;
  p.book = static_cast<uint8_t>(findBook("Gen"));
  p.chapter = 50;
  p.verse = 26;
  CHECK(valid(p));
  CHECK(nextChapter(p));
  CHECK(p.book == findBook("Exod") && p.chapter == 1 && p.verse == 1);
  CHECK(previousChapter(p));
  CHECK(p.book == findBook("Gen") && p.chapter == 50);
  p.book = 0;
  p.chapter = 1;
  CHECK(!previousChapter(p));
  p.book = static_cast<uint8_t>(findBook("Rev"));
  p.chapter = 22;
  CHECK(!nextChapter(p));
  p.verse = 22;
  CHECK(!valid(p));
  Place john;
  CHECK(valid(john));
  CHECK(john.book == findBook("John") && john.chapter == 3 && john.verse == 16);
}

// --- the .conf --------------------------------------------------------------

void testConfParsing() {
  const char* text =
      "[KJV]\r\n"
      "DataPath=./modules/texts/ztext/kjv/\r\n"
      "ModDrv=zText\r\n"
      "BlockType=BOOK\r\n"
      "CompressType=ZIP\r\n"
      "SourceType=OSIS\r\n"
      "Encoding=UTF-8\r\n"
      "Lang=en\r\n"
      "Description=King James Version (1769)\r\n"
      "About=A long text \\\r\n"
      "that continues\r\n"
      "Versification=KJV\r\n";
  Conf conf;
  CHECK(parseConf(text, std::strlen(text), conf));
  CHECK(conf.name == "KJV");
  CHECK(conf.dataPath == "modules/texts/ztext/kjv/");
  CHECK(conf.driver == Driver::ZText);
  CHECK(conf.blockLetter == 'b');
  CHECK(conf.markup == Markup::Osis);
  CHECK(conf.encoding == Encoding::Utf8);
  CHECK(conf.description == "King James Version (1769)");
  CHECK(conf.language == "en");
  CHECK(!conf.locked);
  CHECK(unsupportedReason(conf) == nullptr);

  const char* old = "[Web]\nDataPath=./modules/texts/rawtext/web/\nModDrv=RawText\nSourceType=GBF\n";
  CHECK(parseConf(old, std::strlen(old), conf));
  CHECK(conf.driver == Driver::RawText);
  CHECK(conf.encoding == Encoding::Latin1);  // SWORD's default
  CHECK(conf.markup == Markup::Gbf);
  CHECK(conf.description == "Web");
  CHECK(unsupportedReason(conf) == nullptr);

  const char* chapter = "[X]\nDataPath=a/\nModDrv=zText4\nBlockType=CHAPTER\nCompressType=ZIP\n";
  CHECK(parseConf(chapter, std::strlen(chapter), conf));
  CHECK(conf.driver == Driver::ZText4 && conf.blockLetter == 'c');

  const char* locked = "[Paid]\nDataPath=a/\nModDrv=zText\nCipherKey=\n";
  CHECK(parseConf(locked, std::strlen(locked), conf));
  CHECK(conf.locked);
  CHECK(unsupportedReason(conf) != nullptr);

  const char* commentary = "[MHC]\nDataPath=a/\nModDrv=zCom\n";
  CHECK(parseConf(commentary, std::strlen(commentary), conf));
  CHECK(conf.driver == Driver::Unsupported);
  CHECK(unsupportedReason(conf) != nullptr);

  const char* catholic = "[DRC]\nDataPath=a/\nModDrv=zText\nVersification=Vulg\n";
  CHECK(parseConf(catholic, std::strlen(catholic), conf));
  CHECK(std::strcmp(unsupportedReason(conf), "VERSE NUMBERING NOT SUPPORTED YET") == 0);

  const char* lzss = "[Old]\nDataPath=a/\nModDrv=zText\nCompressType=LZSS\n";
  CHECK(parseConf(lzss, std::strlen(lzss), conf));
  CHECK(unsupportedReason(conf) != nullptr);

  CHECK(!parseConf("no section here", 15, conf));
}

// --- the markup -------------------------------------------------------------

void testOsis() {
  const std::string raw =
      "<title type=\"section\">The Word Made Flesh</title><w lemma=\"strong:G1722\">In</w> "
      "<w lemma=\"strong:G746\">the beginning</w> was the Word<note type=\"study\">or, "
      "<reference osisRef=\"Gen.1.1\">Gen 1:1</reference></note>, and the Word was with "
      "<divineName>God</divineName> &amp; more.";
  const VerseText v = plainVerse(raw, Markup::Osis, Encoding::Utf8);
  CHECK(v.heading == "The Word Made Flesh");
  CHECK(v.text == "In the beginning was the Word, and the Word was with GOD & more.");

  const VerseText milestone = plainVerse("<milestone type=\"x-p\"/>And<lb/>he said", Markup::Osis, Encoding::Utf8);
  CHECK(milestone.text == "And he said");
  const VerseText nested = plainVerse("a<note>x<note>y</note>z</note> b", Markup::Osis, Encoding::Utf8);
  CHECK(nested.text == "a b");
  const VerseText variant = plainVerse("one <rdg>two</rdg> three", Markup::Osis, Encoding::Utf8);
  CHECK(variant.text == "one three");
  const VerseText numeric = plainVerse("caf&#233; &#x2014; end", Markup::Osis, Encoding::Utf8);
  CHECK(numeric.text == "caf\xC3\xA9 \xE2\x80\x94 end");
}

void testThmlAndGbf() {
  const VerseText thml =
      plainVerse("<sync type=\"Strongs\" value=\"G1\"/>Blessed <note>n</note>are they<br/>that mourn", Markup::Thml,
                 Encoding::Utf8);
  CHECK(thml.text == "Blessed are they that mourn");
  const VerseText gbf = plainVerse("<TS>Heading<Ts>In the <FI>beginning<Fi><WH7225> God<RF>a note<Rf> created",
                                   Markup::Gbf, Encoding::Latin1);
  CHECK(gbf.heading == "Heading");
  CHECK(gbf.text == "In the beginning God created");
}

void testEncodings() {
  // Latin-1 e-acute and cp1252's curly quotes.
  const std::string latin =
      std::string("caf") + static_cast<char>(0xE9) + " " + static_cast<char>(0x93) + "x" + static_cast<char>(0x94);
  CHECK(latin1ToUtf8(latin) == "caf\xC3\xA9 \xE2\x80\x9Cx\xE2\x80\x9D");
  CHECK(plainVerse(latin, Markup::Plain, Encoding::Latin1).text == "caf\xC3\xA9 \xE2\x80\x9Cx\xE2\x80\x9D");
  // A module that says UTF-8 but is not is read as Latin-1, not shown broken.
  CHECK(plainVerse(latin, Markup::Plain, Encoding::Utf8).text == "caf\xC3\xA9 \xE2\x80\x9Cx\xE2\x80\x9D");
  CHECK(validUtf8("caf\xC3\xA9"));
  CHECK(!validUtf8("caf\xE9"));
  CHECK(!validUtf8("\xC3"));
  CHECK(plainVerse("  spaced   out ,  text  ", Markup::Plain, Encoding::Utf8).text == "spaced out, text");
}

// --- modules ----------------------------------------------------------------

// The files, in memory.
class MemIo final : public BibleIo {
 public:
  std::map<std::string, std::vector<uint8_t>> files;
  int inflates = 0;
  size_t inflatedBytes = 0;

  int readAt(const char* path, const uint32_t offset, uint8_t* out, const uint32_t length) override {
    const auto it = files.find(path);
    if (it == files.end()) return -1;
    const auto& f = it->second;
    if (offset >= f.size()) return 0;
    const uint32_t n = std::min<uint32_t>(length, static_cast<uint32_t>(f.size() - offset));
    std::memcpy(out, f.data() + offset, n);
    return static_cast<int>(n);
  }

  bool inflate(const char* path, const uint32_t offset, const uint32_t length, const Sink sink,
               void* context) override {
    const auto it = files.find(path);
    if (it == files.end() || offset + length > it->second.size()) return false;
    ++inflates;
    // Inflated in full here, then handed over in small pieces, which is how
    // the device's streaming inflater delivers it.
    std::vector<uint8_t> out(4 * 1024 * 1024);
    mz_ulong outLen = static_cast<mz_ulong>(out.size());
    if (mz_uncompress(out.data(), &outLen, it->second.data() + offset, length) != MZ_OK) return false;
    for (size_t at = 0; at < outLen; at += 300) {
      const size_t n = std::min<size_t>(300, outLen - at);
      inflatedBytes += n;
      if (!sink(context, out.data() + at, n)) return true;
    }
    return true;
  }
};

void put32(std::vector<uint8_t>& v, const uint32_t x) {
  for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i)));
}
void put16(std::vector<uint8_t>& v, const uint32_t x) {
  v.push_back(static_cast<uint8_t>(x));
  v.push_back(static_cast<uint8_t>(x >> 8));
}

// Made-up text for every verse. A few are left out, as real modules do.
std::string verseText(const int bk, const int c, const int v) {
  if (bk == 5 && c == 2 && v == 3) return "";
  char text[96];
  std::snprintf(text, sizeof(text), "<w lemma=\"x\">Verse</w> %s %d:%d.", kBooks[bk].osis, c, v);
  return text;
}

struct Built {
  int testamentEntries[2] = {0, 0};
};

// Writes a module of `driver` under `folder` into the in-memory card.
void writeModule(MemIo& io, const std::string& folder, const Driver driver, const char blockLetter) {
  for (int t = 0; t < 2; ++t) {
    const int firstBook = t == 0 ? 0 : kOldTestamentBooks;
    const int lastBook = t == 0 ? kOldTestamentBooks - 1 : kBookCount - 1;
    const uint32_t count =
        indexOf(lastBook, kBooks[lastBook].chapters, versesIn(lastBook, kBooks[lastBook].chapters)) + 1;
    std::vector<std::string> entries(count);
    std::vector<int> blockOf(count, 0);
    int block = 0;
    for (int bk = firstBook; bk <= lastBook; ++bk) {
      if (blockLetter == 'b' && bk != firstBook) ++block;
      for (int c = 1; c <= kBooks[bk].chapters; ++c) {
        if (blockLetter == 'c' && !(bk == firstBook && c == 1)) ++block;
        if (c == 1) blockOf[indexOf(bk, 0, 0)] = block;
        blockOf[indexOf(bk, c, 0)] = block;
        if (c == 2) entries[indexOf(bk, c, 0)] = "<title>Chapter heading</title>";
        for (int v = 1; v <= versesIn(bk, c); ++v) {
          if (blockLetter == 'v') ++block;
          entries[indexOf(bk, c, v)] = verseText(bk, c, v);
          blockOf[indexOf(bk, c, v)] = block;
        }
      }
    }
    const std::string name = t == 0 ? "ot" : "nt";
    const bool wide = driver == Driver::RawText4 || driver == Driver::ZText4;
    if (driver == Driver::RawText || driver == Driver::RawText4) {
      std::vector<uint8_t> index;
      std::vector<uint8_t> text;
      for (const std::string& e : entries) {
        put32(index, static_cast<uint32_t>(text.size()));
        if (wide) {
          put32(index, static_cast<uint32_t>(e.size()));
        } else {
          put16(index, static_cast<uint32_t>(e.size()));
        }
        text.insert(text.end(), e.begin(), e.end());
      }
      io.files[folder + name + ".vss"] = index;
      io.files[folder + name] = text;
      continue;
    }
    std::vector<uint8_t> verseIndex;
    std::vector<uint8_t> blockIndex;
    std::vector<uint8_t> blocks;
    std::vector<std::string> blockText(static_cast<size_t>(block) + 1);
    for (uint32_t i = 0; i < count; ++i) {
      std::string& bt = blockText[static_cast<size_t>(blockOf[i])];
      put32(verseIndex, static_cast<uint32_t>(blockOf[i]));
      put32(verseIndex, static_cast<uint32_t>(bt.size()));
      if (wide) {
        put32(verseIndex, static_cast<uint32_t>(entries[i].size()));
      } else {
        put16(verseIndex, static_cast<uint32_t>(entries[i].size()));
      }
      bt += entries[i];
    }
    for (const std::string& bt : blockText) {
      std::vector<uint8_t> packed(mz_compressBound(static_cast<mz_ulong>(bt.size())) + 16);
      mz_ulong packedLen = static_cast<mz_ulong>(packed.size());
      mz_compress(packed.data(), &packedLen, reinterpret_cast<const unsigned char*>(bt.data()),
                  static_cast<mz_ulong>(bt.size()));
      put32(blockIndex, static_cast<uint32_t>(blocks.size()));
      put32(blockIndex, static_cast<uint32_t>(packedLen));
      put32(blockIndex, static_cast<uint32_t>(bt.size()));
      blocks.insert(blocks.end(), packed.begin(), packed.begin() + static_cast<long>(packedLen));
    }
    const std::string base = folder + name + "." + blockLetter + "z";
    io.files[base + "v"] = verseIndex;
    io.files[base + "s"] = blockIndex;
    io.files[base + "z"] = blocks;
  }
}

Conf confFor(const Driver driver, const char blockLetter) {
  Conf conf;
  conf.name = "TEST";
  conf.dataPath = "modules/texts/test/";
  conf.driver = driver;
  conf.markup = Markup::Osis;
  conf.encoding = Encoding::Utf8;
  conf.blockLetter = blockLetter;
  conf.compress = driver == Driver::ZText || driver == Driver::ZText4 ? "ZIP" : "";
  return conf;
}

void checkChapter(MemIo& io, const Conf& conf, const int bk, const int c) {
  RawChapter raw;
  CHECK(loadChapter(io, conf, "/Bible/modules/texts/test/", bk, c, raw) == LoadError::None);
  CHECK(static_cast<int>(raw.entries.size()) == versesIn(bk, c) + 1);
  for (int v = 1; v <= versesIn(bk, c) && v < static_cast<int>(raw.entries.size()); ++v) {
    if (raw.entries[static_cast<size_t>(v)] != verseText(bk, c, v)) {
      CHECK(raw.entries[static_cast<size_t>(v)] == verseText(bk, c, v));
      std::printf("  at %s %d:%d\n", kBooks[bk].osis, c, v);
      return;
    }
  }
  CHECK(raw.entries[0] == (c == 2 ? "<title>Chapter heading</title>" : ""));
}

void testModulesRoundTrip() {
  struct Kind {
    Driver driver;
    char letter;
  };
  const Kind kinds[] = {{Driver::RawText, 'b'}, {Driver::RawText4, 'b'}, {Driver::ZText, 'b'},
                        {Driver::ZText, 'c'},   {Driver::ZText, 'v'},    {Driver::ZText4, 'b'}};
  for (const Kind& kind : kinds) {
    MemIo io;
    writeModule(io, "/Bible/modules/texts/test/", kind.driver, kind.letter);
    const Conf conf = confFor(kind.driver, kind.letter);
    // Every chapter of the Bible, from every layout.
    for (int bk = 0; bk < kBookCount; ++bk) {
      for (int c = 1; c <= kBooks[bk].chapters; ++c) checkChapter(io, conf, bk, c);
    }
  }
}

// A module compressed a book at a time is inflated only as far as the chapter
// wanted: Genesis 1 does not inflate the whole of Genesis.
void testInflatingStopsAtTheChapter() {
  MemIo io;
  writeModule(io, "/m/", Driver::ZText, 'b');
  const Conf conf = confFor(Driver::ZText, 'b');
  RawChapter raw;
  CHECK(loadChapter(io, conf, "/m/", 0, 1, raw) == LoadError::None);
  const size_t first = io.inflatedBytes;
  io.inflatedBytes = 0;
  CHECK(loadChapter(io, conf, "/m/", 0, 50, raw) == LoadError::None);
  const size_t last = io.inflatedBytes;
  CHECK(first * 10 < last);
  CHECK(io.inflates == 2);
}

void testMissingAndCorruptFiles() {
  MemIo io;
  writeModule(io, "/m/", Driver::ZText, 'b');
  const Conf conf = confFor(Driver::ZText, 'b');
  RawChapter raw;
  // No New Testament files: an Old Testament-only module.
  io.files.erase("/m/nt.bzv");
  CHECK(loadChapter(io, conf, "/m/", findBook("John"), 3, raw) == LoadError::Missing);
  CHECK(loadChapter(io, conf, "/m/", 0, 1, raw) == LoadError::None);
  // A damaged block.
  auto& bzz = io.files["/m/ot.bzz"];
  for (size_t i = 10; i < 60 && i < bzz.size(); ++i) bzz[i] ^= 0x55;
  CHECK(loadChapter(io, conf, "/m/", 0, 1, raw) == LoadError::Corrupt);
  CHECK(loadChapter(io, conf, "/m/", 0, 99, raw) == LoadError::NoChapter);
  Conf locked = conf;
  locked.locked = true;
  CHECK(loadChapter(io, locked, "/m/", 0, 1, raw) == LoadError::Unsupported);
}

// The chapter as the reader shows it, and where each verse starts in it.
void testTheChapterLayout() {
  MemIo io;
  writeModule(io, "/m/", Driver::ZText, 'c');
  const Conf conf = confFor(Driver::ZText, 'c');
  RawChapter raw;
  CHECK(loadChapter(io, conf, "/m/", 5, 2, raw) == LoadError::None);  // Joshua 2, verse 3 left out
  const ChapterDoc doc = layoutChapter(raw, Markup::Osis, Encoding::Utf8);
  CHECK(doc.versesWithText == versesIn(5, 2) - 1);
  CHECK(doc.text.rfind("Chapter heading\n1  Verse Josh 2:1.", 0) == 0);
  CHECK(doc.verseStart.size() == static_cast<size_t>(versesIn(5, 2)) + 1);
  for (size_t v = 2; v < doc.verseStart.size(); ++v) CHECK(doc.verseStart[v] >= doc.verseStart[v - 1]);
  CHECK(doc.text.compare(doc.verseStart[1], 4, "1  V") == 0);
  CHECK(doc.text.compare(doc.verseStart[4], 4, "4  V") == 0);
  // The verse left out starts where the next one does.
  CHECK(doc.verseStart[3] == doc.verseStart[4]);
  CHECK(doc.text.back() != '\n');
}

}  // namespace

int main() {
  testTheTableAddsUp();
  testTheIndexMatchesSword();
  testPlacesStepAcrossBooks();
  testConfParsing();
  testOsis();
  testThmlAndGbf();
  testEncodings();
  testModulesRoundTrip();
  testInflatingStopsAtTheChapter();
  testMissingAndCorruptFiles();
  testTheChapterLayout();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
