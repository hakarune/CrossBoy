#pragma once

// FORK CHANGE (CrossRetro): a verse as a module stores it, turned into the
// plain text the reader draws. Freestanding.
//
// SWORD modules mark their text up in OSIS (XML), ThML (HTML-like) or GBF
// (<XX> codes). What the reader keeps:
//
//   - the words, with every tag dropped;
//   - section titles, returned apart so they can stand above the verse;
//   - the divine name (OSIS <divineName>) in capitals, as print Bibles set it.
//
// What it drops, contents and all: footnotes and cross-references (OSIS and
// ThML <note>, GBF <RF>...<Rf>), and OSIS variant readings (<rdg>). Strong's
// numbers and morphology are attributes, so they go with their tags.
//
// Latin-1 text, and UTF-8 that turns out not to be, is converted to UTF-8.

#include <cstdint>
#include <string>
#include <vector>

#include "BibleModule.h"

namespace bible {

struct VerseText {
  std::string heading;  // a section title the verse carries, or empty
  std::string text;     // the words, single-spaced, trimmed
};

VerseText plainVerse(const std::string& raw, Markup markup, Encoding encoding);

// A chapter laid out for reading: a paragraph per verse, each starting with its
// number, section titles on lines of their own above the verse they head.
struct ChapterDoc {
  std::string text;
  // Where each verse's paragraph starts in `text`: [v] for verse v, from 1.
  // A verse the module leaves out starts where the next one does.
  std::vector<uint32_t> verseStart;
  // How many of the chapter's verses had any text at all.
  int versesWithText = 0;
};

// Gathers a chapter as loadChapter hands it over, a verse at a time, each
// reduced to plain words as it comes so its markup is never kept.
//
//   ChapterWords words(count, conf.markup, conf.encoding);
//   loadChapter(io, conf, folder, book, chapter, &ChapterWords::add, &words);
struct ChapterWords {
  ChapterWords(int verses, Markup markup, Encoding encoding)
      : entries(static_cast<size_t>(verses) + 1), markup(markup), encoding(encoding) {}
  // Index 0 is the chapter's heading entry, 1..n the verses.
  std::vector<VerseText> entries;
  Markup markup;
  Encoding encoding;
  static void add(void* context, int entry, std::string& raw);
};

ChapterDoc layoutChapter(const ChapterWords& words);

// Latin-1 (cp1252 for 0x80-0x9F) to UTF-8.
std::string latin1ToUtf8(const std::string& in);
bool validUtf8(const std::string& in);

}  // namespace bible
