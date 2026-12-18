// FORK CHANGE (CrossRetro): the Bible reader's core, on a laptop. The modules
// read here are written by the test itself, with made-up verse text, in every
// layout, compression and versification the reader supports, locked and not.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "BibleCanon.h"
#include "BibleCipher.h"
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

const Canon& canonNamed(const char* name) { return *findCanon(name); }

// --- the versifications -----------------------------------------------------

void testTheKjvTableAddsUp() {
  const Canon& k = kjv();
  CHECK(bookCount(k) == kStandardBooks && k.oldTestament == kStandardOldTestament);
  int chapters[2] = {0, 0};
  int verses[2] = {0, 0};
  for (int i = 0; i < bookCount(k); ++i) {
    const int bk = k.books[i].book;
    CHECK(bk == i);  // the catalogue's first 66 are the KJV's, in its order
    for (int c = 1; c <= chaptersIn(k, bk); ++c) {
      CHECK(versesIn(k, bk, c) > 0);
      verses[testamentOf(k, bk)] += versesIn(k, bk, c);
      ++chapters[testamentOf(k, bk)];
    }
    CHECK(versesIn(k, bk, 0) == 0);
    CHECK(versesIn(k, bk, chaptersIn(k, bk) + 1) == 0);
  }
  CHECK(chapters[0] == 929 && chapters[1] == 260);
  CHECK(verses[0] == 23145 && verses[1] == 7957);
  CHECK(versesIn(k, findBook("Ps"), 119) == 176);
  CHECK(versesIn(k, findBook("Ps"), 117) == 2);
  CHECK(versesIn(k, findBook("John"), 3) == 36);
  CHECK(versesIn(k, findBook("Gen"), 1) == 31);
  CHECK(versesIn(k, findBook("Rev"), 22) == 21);
  CHECK(chaptersIn(k, findBook("Matt")) == 28);
  CHECK(findBook("Matt") == kStandardOldTestament);
  CHECK(findBook("Nope") == -1);
  CHECK(!hasBook(k, findBook("Tob")));
  for (int i = 0; i < kCatalogBooks; ++i) CHECK(std::strlen(kBooks[i].label) <= 6);
}

void testEveryVersification() {
  CHECK(findCanon("") == &kjv());
  CHECK(findCanon("kjv") == &kjv());
  CHECK(findCanon("Nonsense") == nullptr);
  for (const Canon& canon : kCanons) {
    CHECK(findCanon(canon.name) == &canon);
    CHECK(canon.oldTestament > 0);
    for (int t = 0; t < 2; ++t) {
      const int from = t == 0 ? 0 : canon.oldTestament;
      const int to = t == 0 ? canon.oldTestament : bookCount(canon);
      if (from == to) continue;
      // The first verse is entry 4 and the last is the last entry.
      const int firstBook = canon.books[from].book;
      const int lastBook = canon.books[to - 1].book;
      const int lastChapter = chaptersIn(canon, lastBook);
      CHECK(indexOf(canon, firstBook, 1, 1) == 4);
      CHECK(indexOf(canon, lastBook, lastChapter, versesIn(canon, lastBook, lastChapter)) ==
            entriesIn(canon, t) - 1);
    }
    // No book twice, and every chapter has verses.
    for (int i = 0; i < bookCount(canon); ++i) {
      CHECK(positionOf(canon, canon.books[i].book) == i);
      for (int c = 1; c <= chaptersIn(canon, canon.books[i].book); ++c) {
        CHECK(versesIn(canon, canon.books[i].book, c) > 0);
      }
    }
  }
}

// The index sizes of real modules, measured from their .bzv files: KJV (KJV,
// ASV, ESV, NASB...), NRSV (Geneva 1599, ERV, EMTV), NRSVA (eBible's KJV with
// the Apocrypha), Vulg (CPDV) and KJVA.
void testTheIndexMatchesRealModules() {
  CHECK(entriesIn(canonNamed("KJV"), 0) == 24115 && entriesIn(canonNamed("KJV"), 1) == 8246);
  CHECK(entriesIn(canonNamed("NRSV"), 0) == 24115 && entriesIn(canonNamed("NRSV"), 1) == 8248);
  CHECK(entriesIn(canonNamed("NRSVA"), 0) == 31027 && entriesIn(canonNamed("NRSVA"), 1) == 8248);
  CHECK(entriesIn(canonNamed("Vulg"), 0) == 28985 && entriesIn(canonNamed("Vulg"), 1) == 9714);
  CHECK(entriesIn(canonNamed("KJVA"), 0) == 30028 && entriesIn(canonNamed("KJVA"), 1) == 8246);
  const Canon& k = kjv();
  CHECK(indexOf(k, findBook("Gen"), 1, 0) == 3);
  CHECK(indexOf(k, findBook("Gen"), 0, 0) == 2);
  CHECK(indexOf(k, findBook("Gen"), 2, 1) == 36);
  CHECK(indexOf(k, findBook("Exod"), 1, 1) == 1588);
  CHECK(indexOf(k, findBook("Matt"), 1, 1) == 4);
}

void testPlacesStepAcrossBooks() {
  const Canon& k = kjv();
  Place p;
  p.book = static_cast<uint8_t>(findBook("Gen"));
  p.chapter = 50;
  p.verse = 26;
  CHECK(valid(k, p));
  CHECK(nextChapter(k, p));
  CHECK(p.book == findBook("Exod") && p.chapter == 1 && p.verse == 1);
  CHECK(previousChapter(k, p));
  CHECK(p.book == findBook("Gen") && p.chapter == 50);
  p.book = 0;
  p.chapter = 1;
  CHECK(!previousChapter(k, p));
  p.book = static_cast<uint8_t>(findBook("Rev"));
  p.chapter = 22;
  CHECK(!nextChapter(k, p));
  p.verse = 22;
  CHECK(!valid(k, p));
  Place john;
  CHECK(valid(k, john));
  // After Malachi comes Matthew in the KJV, and the Apocrypha in the KJVA.
  const Canon& kjva = canonNamed("KJVA");
  Place mal;
  mal.book = static_cast<uint8_t>(findBook("Mal"));
  mal.chapter = 4;
  mal.verse = 1;
  Place next = mal;
  CHECK(nextChapter(k, next) && next.book == findBook("Matt"));
  next = mal;
  CHECK(nextChapter(kjva, next) && next.book >= kStandardBooks);
  // Synodal puts James straight after Acts.
  const Canon& synodal = canonNamed("Synodal");
  Place acts;
  acts.book = static_cast<uint8_t>(findBook("Acts"));
  acts.chapter = 28;
  acts.verse = 1;
  CHECK(nextChapter(synodal, acts) && acts.book == findBook("Jas"));
}

void testNearestPlace() {
  const Canon& k = kjv();
  // Tobit is not in the KJV: the first book of the Old Testament.
  Place tob;
  tob.book = static_cast<uint8_t>(findBook("Tob"));
  tob.chapter = 3;
  tob.verse = 2;
  CHECK(valid(canonNamed("KJVA"), tob));
  CHECK(!nearest(k, tob));
  CHECK(tob.book == findBook("Gen") && tob.chapter == 1 && tob.verse == 1);
  // A chapter past the end: the last verse of the last chapter.
  Place mal;
  mal.book = static_cast<uint8_t>(findBook("Mal"));
  mal.chapter = 4;
  mal.verse = 6;
  CHECK(valid(k, mal));
  const Canon& nrsv = canonNamed("NRSV");
  const bool same = nearest(nrsv, mal);
  CHECK(valid(nrsv, mal));
  CHECK(same == (chaptersIn(nrsv, findBook("Mal")) >= 4));
  // The same place where it exists.
  Place john;
  CHECK(nearest(canonNamed("Vulg"), john));
  CHECK(john.book == findBook("John") && john.chapter == 3 && john.verse == 16);
  // An Old Testament-only versification sends the New Testament to the Old.
  Place matt;
  matt.book = static_cast<uint8_t>(findBook("Matt"));
  matt.chapter = 1;
  matt.verse = 1;
  CHECK(!nearest(canonNamed("MT"), matt));
  CHECK(valid(canonNamed("MT"), matt));
}

// --- the cipher -------------------------------------------------------------

void testTheCipher() {
  const char* key = "testkey1";
  Sapphire master;
  master.initialize(reinterpret_cast<const uint8_t*>(key), std::strlen(key));
  const std::string plain = "In the beginning God created the heaven and the earth.";
  Sapphire enc = master;
  std::string cipher = plain;
  for (char& c : cipher) c = static_cast<char>(enc.encrypt(static_cast<uint8_t>(c)));
  CHECK(cipher != plain);
  Sapphire dec = master;
  std::string back = cipher;
  for (char& c : back) c = static_cast<char>(dec.decrypt(static_cast<uint8_t>(c)));
  CHECK(back == plain);
  // Another key does not undo it.
  Sapphire other;
  other.initialize(reinterpret_cast<const uint8_t*>("testkey2"), 8);
  std::string wrong = cipher;
  for (char& c : wrong) c = static_cast<char>(other.decrypt(static_cast<uint8_t>(c)));
  CHECK(wrong != plain);
  // A key and the same key twice are different keys (SWORD adds the length).
  Sapphire doubled;
  doubled.initialize(reinterpret_cast<const uint8_t*>("testkey1testkey1"), 16);
  std::string twice = cipher;
  for (char& c : twice) c = static_cast<char>(doubled.decrypt(static_cast<uint8_t>(c)));
  CHECK(twice != plain);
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
  CHECK(!conf.hasCipher);
  CHECK(unsupportedReason(conf) == nullptr);
  CHECK(canonOf(conf) == &kjv());

  const char* old = "[Web]\nDataPath=./modules/texts/rawtext/web/\nModDrv=RawText\nSourceType=GBF\n";
  CHECK(parseConf(old, std::strlen(old), conf));
  CHECK(conf.driver == Driver::RawText);
  CHECK(conf.encoding == Encoding::Latin1);  // SWORD's default
  CHECK(conf.markup == Markup::Gbf);
  CHECK(conf.description == "Web");
  CHECK(unsupportedReason(conf) == nullptr);
  CHECK(canonOf(conf) == &kjv());  // none named is the KJV's

  const char* chapter = "[X]\nDataPath=a/\nModDrv=zText4\nBlockType=CHAPTER\nCompressType=ZIP\n";
  CHECK(parseConf(chapter, std::strlen(chapter), conf));
  CHECK(conf.driver == Driver::ZText4 && conf.blockLetter == 'c');

  const char* locked = "[Paid]\nDataPath=a/\nModDrv=zText\nCipherKey=\n";
  CHECK(parseConf(locked, std::strlen(locked), conf));
  CHECK(conf.hasCipher && conf.cipherKey.empty());
  CHECK(std::strcmp(unsupportedReason(conf), "LOCKED: PUT ITS KEY IN ITS .CONF") == 0);

  const char* unlocked = "[Paid]\nDataPath=a/\nModDrv=zText\nCipherKey=abcd1234\n";
  CHECK(parseConf(unlocked, std::strlen(unlocked), conf));
  CHECK(conf.hasCipher && conf.cipherKey == "abcd1234");
  CHECK(unsupportedReason(conf) == nullptr);

  const char* personal = "[Paid]\nDataPath=a/\nModDrv=zText\nCipherKey=abcd-efgh-ijkl-mnop-qrst\n";
  CHECK(parseConf(personal, std::strlen(personal), conf));
  CHECK(unsupportedReason(conf) != nullptr);

  const char* commentary = "[MHC]\nDataPath=a/\nModDrv=zCom\n";
  CHECK(parseConf(commentary, std::strlen(commentary), conf));
  CHECK(conf.driver == Driver::Unsupported);
  CHECK(unsupportedReason(conf) != nullptr);

  const char* catholic = "[DRC]\nDataPath=a/\nModDrv=zText\nVersification=Vulg\n";
  CHECK(parseConf(catholic, std::strlen(catholic), conf));
  CHECK(unsupportedReason(conf) == nullptr);
  CHECK(canonOf(conf) == findCanon("Vulg"));

  const char* unknown = "[X]\nDataPath=a/\nModDrv=zText\nVersification=Martian\n";
  CHECK(parseConf(unknown, std::strlen(unknown), conf));
  CHECK(std::strcmp(unsupportedReason(conf), "UNKNOWN VERSE NUMBERING") == 0);

  const char* lzss = "[Old]\nDataPath=a/\nModDrv=zText\nCompressType=LZSS\n";
  CHECK(parseConf(lzss, std::strlen(lzss), conf));
  CHECK(unsupportedReason(conf) == nullptr);

  const char* bzip = "[New]\nDataPath=a/\nModDrv=zText\nCompressType=BZIP2\n";
  CHECK(parseConf(bzip, std::strlen(bzip), conf));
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

  bool inflate(const Fill fill, void* fillContext, const Sink sink, void* sinkContext) override {
    ++inflates;
    std::vector<uint8_t> in;
    const uint8_t* data = nullptr;
    for (size_t n = fill(fillContext, &data); n > 0; n = fill(fillContext, &data)) in.insert(in.end(), data, data + n);
    // Inflated in full here, then handed over in small pieces, which is how
    // the device's streaming inflater delivers it.
    std::vector<uint8_t> out(4 * 1024 * 1024);
    mz_ulong outLen = static_cast<mz_ulong>(out.size());
    if (mz_uncompress(out.data(), &outLen, in.data(), static_cast<mz_ulong>(in.size())) != MZ_OK) return false;
    for (size_t at = 0; at < outLen; at += 300) {
      const size_t n = std::min<size_t>(300, outLen - at);
      inflatedBytes += n;
      if (!sink(sinkContext, out.data() + at, n)) return true;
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

// SWORD's LZSS, the writing side, for the tests: literals, and matches found
// through the last place each three bytes were seen. The reader must undo it
// exactly as SWORD's own reader would.
std::vector<uint8_t> lzssEncode(const std::string& in) {
  constexpr int kRing = 4096;
  constexpr int kMaxMatch = 18;
  std::vector<uint8_t> out;
  std::map<uint32_t, size_t> seen;
  size_t i = 0;
  int r = kRing - kMaxMatch;
  while (i < in.size()) {
    const size_t flagAt = out.size();
    out.push_back(0);
    uint8_t flags = 0;
    for (int item = 0; item < 8 && i < in.size(); ++item) {
      size_t best = 0;
      size_t distance = 0;
      if (i + 3 <= in.size()) {
        const uint32_t key = static_cast<uint8_t>(in[i]) | (static_cast<uint8_t>(in[i + 1]) << 8) |
                             (static_cast<uint32_t>(static_cast<uint8_t>(in[i + 2])) << 16);
        const auto it = seen.find(key);
        if (it != seen.end() && i - it->second <= static_cast<size_t>(kRing - kMaxMatch)) {
          const size_t from = it->second;
          size_t len = 0;
          while (len < static_cast<size_t>(kMaxMatch) && i + len < in.size() && in[from + len] == in[i + len]) ++len;
          if (len >= 3) {
            best = len;
            distance = i - from;
          }
        }
      }
      const size_t step = best > 0 ? best : 1;
      for (size_t k = 0; k < step && i + k + 3 <= in.size(); ++k) {
        const uint32_t key = static_cast<uint8_t>(in[i + k]) | (static_cast<uint8_t>(in[i + k + 1]) << 8) |
                             (static_cast<uint32_t>(static_cast<uint8_t>(in[i + k + 2])) << 16);
        seen[key] = i + k;
      }
      if (best == 0) {
        flags = static_cast<uint8_t>(flags | (1u << item));
        out.push_back(static_cast<uint8_t>(in[i]));
      } else {
        const int pos = (r - static_cast<int>(distance)) & (kRing - 1);
        out.push_back(static_cast<uint8_t>(pos & 0xFF));
        out.push_back(static_cast<uint8_t>(((pos >> 4) & 0xF0) | (static_cast<int>(best) - 3)));
      }
      r = (r + static_cast<int>(step)) & (kRing - 1);
      i += step;
    }
    out[flagAt] = flags;
  }
  return out;
}

// Made-up text for every verse. A few are left out, as real modules do.
std::string verseText(const int bk, const int c, const int v) {
  if (bk == 5 && c == 2 && v == 3) return "";
  char text[96];
  std::snprintf(text, sizeof(text), "<w lemma=\"x\">Verse</w> %s %d:%d.", kBooks[bk].osis, c, v);
  return text;
}

struct Kind {
  Driver driver = Driver::ZText;
  char letter = 'b';
  const char* compress = "ZIP";
  const char* versification = "KJV";
  const char* key = "";
};

void encipher(std::string& text, const Kind& kind) {
  if (*kind.key == '\0') return;
  Sapphire s;
  s.initialize(reinterpret_cast<const uint8_t*>(kind.key), std::strlen(kind.key));
  for (char& c : text) c = static_cast<char>(s.encrypt(static_cast<uint8_t>(c)));
}

// Writes a module of this kind under `folder` into the in-memory card.
void writeModule(MemIo& io, const std::string& folder, const Kind& kind) {
  const Canon& canon = canonNamed(kind.versification);
  for (int t = 0; t < 2; ++t) {
    const int from = t == 0 ? 0 : canon.oldTestament;
    const int to = t == 0 ? canon.oldTestament : bookCount(canon);
    if (from == to) continue;
    const uint32_t count = entriesIn(canon, t);
    std::vector<std::string> entries(count);
    std::vector<int> blockOf(count, 0);
    int block = 0;
    for (int i = from; i < to; ++i) {
      const int bk = canon.books[i].book;
      if (kind.letter == 'b' && i != from) ++block;
      for (int c = 1; c <= chaptersIn(canon, bk); ++c) {
        if (kind.letter == 'c' && !(i == from && c == 1)) ++block;
        if (c == 1) blockOf[indexOf(canon, bk, 0, 0)] = block;
        blockOf[indexOf(canon, bk, c, 0)] = block;
        if (c == 2) entries[indexOf(canon, bk, c, 0)] = "<title>Chapter heading</title>";
        for (int v = 1; v <= versesIn(canon, bk, c); ++v) {
          if (kind.letter == 'v') ++block;
          entries[indexOf(canon, bk, c, v)] = verseText(bk, c, v);
          blockOf[indexOf(canon, bk, c, v)] = block;
        }
      }
    }
    const std::string name = t == 0 ? "ot" : "nt";
    const bool wide = kind.driver == Driver::RawText4 || kind.driver == Driver::ZText4;
    if (kind.driver == Driver::RawText || kind.driver == Driver::RawText4) {
      std::vector<uint8_t> index;
      std::vector<uint8_t> text;
      for (std::string e : entries) {
        encipher(e, kind);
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
      std::string packed;
      if (std::strcmp(kind.compress, "LZSS") == 0) {
        const std::vector<uint8_t> z = lzssEncode(bt);
        packed.assign(z.begin(), z.end());
      } else {
        std::vector<uint8_t> z(mz_compressBound(static_cast<mz_ulong>(bt.size())) + 16);
        mz_ulong zLen = static_cast<mz_ulong>(z.size());
        mz_compress(z.data(), &zLen, reinterpret_cast<const unsigned char*>(bt.data()),
                    static_cast<mz_ulong>(bt.size()));
        packed.assign(z.begin(), z.begin() + static_cast<long>(zLen));
      }
      encipher(packed, kind);
      put32(blockIndex, static_cast<uint32_t>(blocks.size()));
      put32(blockIndex, static_cast<uint32_t>(packed.size()));
      put32(blockIndex, static_cast<uint32_t>(bt.size()));
      blocks.insert(blocks.end(), packed.begin(), packed.end());
    }
    const std::string base = folder + name + "." + kind.letter + "z";
    io.files[base + "v"] = verseIndex;
    io.files[base + "s"] = blockIndex;
    io.files[base + "z"] = blocks;
  }
}

Conf confFor(const Kind& kind) {
  Conf conf;
  conf.name = "TEST";
  conf.dataPath = "modules/texts/test/";
  conf.driver = kind.driver;
  conf.markup = Markup::Osis;
  conf.encoding = Encoding::Utf8;
  conf.blockLetter = kind.letter;
  conf.versification = kind.versification;
  conf.compress = kind.driver == Driver::ZText || kind.driver == Driver::ZText4 ? kind.compress : "";
  conf.hasCipher = *kind.key != '\0';
  conf.cipherKey = kind.key;
  return conf;
}

// Loads a chapter the way the reader does, and counts the calls.
struct Loaded {
  LoadError error = LoadError::None;
  ChapterWords words;
  int calls = 0;
  int twice = 0;
  std::vector<int> seen;
  Loaded(int verses, const Conf& conf) : words(verses, conf.markup, conf.encoding), seen(verses + 1, 0) {}
  static void add(void* context, const int entry, std::string& raw) {
    auto* l = static_cast<Loaded*>(context);
    ++l->calls;
    if (entry >= 0 && entry < static_cast<int>(l->seen.size()) && l->seen[entry]++ > 0) ++l->twice;
    ChapterWords::add(&l->words, entry, raw);
  }
};

Loaded load(MemIo& io, const Conf& conf, const std::string& folder, const int bk, const int c) {
  const int verses = versesIn(*canonOf(conf), bk, c);
  Loaded l(verses > 0 ? verses : 0, conf);
  l.error = loadChapter(io, conf, folder, bk, c, &Loaded::add, &l);
  return l;
}

bool checkChapter(MemIo& io, const Conf& conf, const int bk, const int c) {
  const Loaded l = load(io, conf, "/Bible/modules/texts/test/", bk, c);
  const int verses = versesIn(*canonOf(conf), bk, c);
  bool ok = l.error == LoadError::None && static_cast<int>(l.words.entries.size()) == verses + 1 && l.twice == 0;
  for (int v = 1; ok && v <= verses; ++v) {
    ok = l.words.entries[static_cast<size_t>(v)].text == plainVerse(verseText(bk, c, v), Markup::Osis, Encoding::Utf8).text;
  }
  if (ok) ok = l.words.entries[0].heading == (c == 2 ? "Chapter heading" : "");
  CHECK(ok);
  if (!ok) std::printf("  at %s %s %d (%s)\n", conf.versification.c_str(), kBooks[bk].osis, c, conf.compress.c_str());
  return ok;
}

void testModulesRoundTrip() {
  Kind kinds[12];
  kinds[0].driver = Driver::RawText;
  kinds[1].driver = Driver::RawText4;
  kinds[2].driver = Driver::ZText;
  kinds[3].letter = 'c';
  kinds[4].letter = 'v';
  kinds[5].driver = Driver::ZText4;
  kinds[6].compress = "LZSS";
  kinds[7].compress = "LZSS";
  kinds[7].letter = 'c';
  kinds[7].versification = "NRSVA";
  kinds[8].key = "unlock-me";  // a key with one dash is an ordinary key
  kinds[9].driver = Driver::RawText;
  kinds[9].key = "Sapphire";
  kinds[10].compress = "LZSS";
  kinds[10].key = "both";
  kinds[11].versification = "Vulg";
  for (const Kind& kind : kinds) {
    MemIo io;
    writeModule(io, "/Bible/modules/texts/test/", kind);
    const Conf conf = confFor(kind);
    CHECK(unsupportedReason(conf) == nullptr);
    // Every chapter of every book, from every layout.
    const Canon& canon = *canonOf(conf);
    for (int i = 0; i < bookCount(canon); ++i) {
      const int bk = canon.books[i].book;
      for (int c = 1; c <= chaptersIn(canon, bk); ++c) {
        if (!checkChapter(io, conf, bk, c)) break;
      }
    }
  }
  // Every other versification, book-blocked zText: a chapter of every book.
  for (const Canon& canon : kCanons) {
    Kind kind;
    kind.versification = canon.name;
    MemIo io;
    writeModule(io, "/Bible/modules/texts/test/", kind);
    const Conf conf = confFor(kind);
    for (int i = 0; i < bookCount(canon); ++i) {
      const int bk = canon.books[i].book;
      checkChapter(io, conf, bk, chaptersIn(canon, bk));
      checkChapter(io, conf, bk, 1);
    }
  }
}

// The wrong key reads as damage, not as gibberish verses.
void testTheWrongKey() {
  Kind kind;
  kind.key = "right";
  MemIo io;
  writeModule(io, "/m/", kind);
  Conf conf = confFor(kind);
  conf.cipherKey = "wrong";
  const Loaded l = load(io, conf, "/m/", findBook("John"), 3);
  CHECK(l.error == LoadError::Corrupt);
}

// A module compressed a book at a time is inflated only as far as the chapter
// wanted: Genesis 1 does not inflate the whole of Genesis.
void testInflatingStopsAtTheChapter() {
  MemIo io;
  Kind kind;
  writeModule(io, "/m/", kind);
  const Conf conf = confFor(kind);
  CHECK(load(io, conf, "/m/", 0, 1).error == LoadError::None);
  const size_t first = io.inflatedBytes;
  io.inflatedBytes = 0;
  CHECK(load(io, conf, "/m/", 0, 50).error == LoadError::None);
  const size_t last = io.inflatedBytes;
  CHECK(first * 10 < last);
  CHECK(io.inflates == 2);
}

void testMissingAndCorruptFiles() {
  MemIo io;
  Kind kind;
  writeModule(io, "/m/", kind);
  const Conf conf = confFor(kind);
  // No New Testament files: an Old Testament-only module.
  io.files.erase("/m/nt.bzv");
  CHECK(load(io, conf, "/m/", findBook("John"), 3).error == LoadError::Missing);
  CHECK(load(io, conf, "/m/", 0, 1).error == LoadError::None);
  // A block cut short, as in a copy that did not finish.
  std::vector<uint8_t>& bzz = io.files["/m/ot.bzz"];
  bzz.resize(bzz.size() - 200);
  CHECK(load(io, conf, "/m/", findBook("Mal"), 4).error != LoadError::None);
  // A damaged block.
  for (size_t i = 10; i < 60 && i < bzz.size(); ++i) bzz[i] ^= 0x55;
  CHECK(load(io, conf, "/m/", 0, 1).error == LoadError::Corrupt);
  CHECK(load(io, conf, "/m/", 0, 99).error == LoadError::NoChapter);
  CHECK(load(io, conf, "/m/", findBook("Tob"), 1).error == LoadError::NoChapter);
  Conf locked = conf;
  locked.hasCipher = true;
  CHECK(load(io, locked, "/m/", 0, 1).error == LoadError::Unsupported);
}

// Verses linked to the one before them (one paragraph for John 3:2-4) are
// handed over once, and shown once, under the first.
void testLinkedVerses() {
  for (const Driver driver : {Driver::ZText, Driver::RawText}) {
    MemIo io;
    Kind kind;
    kind.driver = driver;
    writeModule(io, "/m/", kind);
    const Conf conf = confFor(kind);
    const int john = findBook("John");
    const bool raw = driver == Driver::RawText;
    std::vector<uint8_t>& index = io.files[raw ? "/m/nt.vss" : "/m/nt.bzv"];
    const size_t width = raw ? 6 : 10;
    const size_t two = indexOf(kjv(), john, 3, 2) * width;
    for (int v = 3; v <= 4; ++v) {
      std::copy(index.begin() + static_cast<long>(two), index.begin() + static_cast<long>(two + width),
                index.begin() + static_cast<long>(indexOf(kjv(), john, 3, v) * width));
    }
    const Loaded l = load(io, conf, "/m/", john, 3);
    CHECK(l.error == LoadError::None);
    CHECK(l.seen[2] == 1 && l.seen[3] == 0 && l.seen[4] == 0 && l.seen[5] == 1);
    const ChapterDoc doc = layoutChapter(l.words);
    CHECK(doc.text.find("John 3:2.") != std::string::npos);
    CHECK(doc.text.find("John 3:2.") == doc.text.rfind("John 3:2."));
    CHECK(doc.verseStart[3] == doc.verseStart[5] && doc.verseStart[4] == doc.verseStart[5]);
  }
}

// The chapter as the reader shows it, and where each verse starts in it.
void testTheChapterLayout() {
  MemIo io;
  Kind kind;
  kind.letter = 'c';
  writeModule(io, "/m/", kind);
  const Conf conf = confFor(kind);
  const Loaded l = load(io, conf, "/m/", 5, 2);  // Joshua 2, verse 3 left out
  CHECK(l.error == LoadError::None);
  CHECK(l.calls == versesIn(kjv(), 5, 2));  // the heading and every verse but one
  const ChapterDoc doc = layoutChapter(l.words);
  CHECK(doc.versesWithText == versesIn(kjv(), 5, 2) - 1);
  CHECK(doc.text.rfind("Chapter heading\n1  Verse Josh 2:1.", 0) == 0);
  CHECK(doc.verseStart.size() == static_cast<size_t>(versesIn(kjv(), 5, 2)) + 1);
  for (size_t v = 2; v < doc.verseStart.size(); ++v) CHECK(doc.verseStart[v] >= doc.verseStart[v - 1]);
  CHECK(doc.text.compare(doc.verseStart[1], 4, "1  V") == 0);
  CHECK(doc.text.compare(doc.verseStart[4], 4, "4  V") == 0);
  // The verse left out starts where the next one does.
  CHECK(doc.verseStart[3] == doc.verseStart[4]);
  CHECK(doc.text.back() != '\n');
}

}  // namespace

int main() {
  testTheKjvTableAddsUp();
  testEveryVersification();
  testTheIndexMatchesRealModules();
  testPlacesStepAcrossBooks();
  testNearestPlace();
  testTheCipher();
  testConfParsing();
  testOsis();
  testThmlAndGbf();
  testEncodings();
  testModulesRoundTrip();
  testTheWrongKey();
  testInflatingStopsAtTheChapter();
  testMissingAndCorruptFiles();
  testTheChapterLayout();
  testLinkedVerses();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
