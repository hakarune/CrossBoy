// FORK CHANGE (CrossRetro): a module's verse markup to plain text. See
// BibleText.h.

#include "BibleText.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace bible {

namespace {

// cp1252's printable characters in 0x80-0x9F, as Unicode; 0 where undefined.
const uint16_t kCp1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                              0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                              0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

void appendUtf8(std::string& out, const uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x110000) {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

// The tag's name, lowercased for XML-ish markup, as written for GBF; and
// whether it is a closing tag ("</x>") or self-closing ("<x/>").
struct Tag {
  std::string name;
  bool closing = false;
  bool selfClosing = false;
  std::string body;  // everything between < and >
};

Tag readTag(const std::string& body, const bool lowercase) {
  Tag tag;
  tag.body = body;
  size_t i = 0;
  if (i < body.size() && body[i] == '/') {
    tag.closing = true;
    ++i;
  }
  while (i < body.size() && body[i] != ' ' && body[i] != '/' && body[i] != '\t' && body[i] != '\n') {
    const char c = body[i++];
    tag.name.push_back(lowercase ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c);
  }
  tag.selfClosing = !body.empty() && body.back() == '/';
  return tag;
}

// Entities: the five XML ones and numeric references.
void appendEntity(std::string& out, const std::string& name) {
  if (name == "amp") {
    out.push_back('&');
  } else if (name == "lt") {
    out.push_back('<');
  } else if (name == "gt") {
    out.push_back('>');
  } else if (name == "quot") {
    out.push_back('"');
  } else if (name == "apos") {
    out.push_back('\'');
  } else if (name == "nbsp") {
    out.push_back(' ');
  } else if (name.size() > 1 && name[0] == '#') {
    const bool hex = name[1] == 'x' || name[1] == 'X';
    const uint32_t cp = static_cast<uint32_t>(std::strtoul(name.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10));
    if (cp > 0) appendUtf8(out, cp);
  }
}

// Appends `c`, upper-casing ASCII letters inside the divine name.
void put(std::string& out, const char c, const bool caps) {
  out.push_back(caps ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c);
}

// Collapses runs of white space to one space and trims both ends.
std::string tidy(const std::string& in) {
  std::string out;
  bool space = false;
  for (const char c : in) {
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
      space = !out.empty();
      continue;
    }
    if (space) out.push_back(' ');
    space = false;
    out.push_back(c);
  }
  // No space before closing punctuation, which a dropped tag can leave behind.
  std::string fixed;
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] == ' ' && i + 1 < out.size() && std::strchr(",.;:!?)", out[i + 1]) != nullptr) continue;
    fixed.push_back(out[i]);
  }
  return fixed;
}

bool skipsContent(const Tag& tag, const Markup markup) {
  if (markup == Markup::Gbf) return tag.name == "RF";
  return tag.name == "note" || tag.name == "rdg" || tag.name == "scripref";
}

bool endsSkip(const Tag& tag, const Markup markup) {
  if (markup == Markup::Gbf) return tag.name == "Rf";
  return tag.closing && (tag.name == "note" || tag.name == "rdg" || tag.name == "scripref");
}

bool startsTitle(const Tag& tag, const Markup markup) {
  if (markup == Markup::Gbf) return tag.name == "TS";
  return !tag.closing && !tag.selfClosing && (tag.name == "title" || tag.name == "head");
}

bool endsTitle(const Tag& tag, const Markup markup) {
  if (markup == Markup::Gbf) return tag.name == "Ts";
  return tag.closing && (tag.name == "title" || tag.name == "head");
}

}  // namespace

std::string latin1ToUtf8(const std::string& in) {
  std::string out;
  out.reserve(in.size() + in.size() / 8);
  for (const char ch : in) {
    const uint8_t c = static_cast<uint8_t>(ch);
    if (c < 0x80) {
      out.push_back(ch);
    } else if (c < 0xA0) {
      if (kCp1252[c - 0x80] != 0) appendUtf8(out, kCp1252[c - 0x80]);
    } else {
      appendUtf8(out, c);
    }
  }
  return out;
}

bool validUtf8(const std::string& in) {
  size_t i = 0;
  while (i < in.size()) {
    const uint8_t c = static_cast<uint8_t>(in[i]);
    int more = 0;
    if (c < 0x80) {
      more = 0;
    } else if ((c & 0xE0) == 0xC0 && c >= 0xC2) {
      more = 1;
    } else if ((c & 0xF0) == 0xE0) {
      more = 2;
    } else if ((c & 0xF8) == 0xF0 && c <= 0xF4) {
      more = 3;
    } else {
      return false;
    }
    for (int k = 1; k <= more; ++k) {
      if (i + static_cast<size_t>(k) >= in.size()) return false;
      if ((static_cast<uint8_t>(in[i + static_cast<size_t>(k)]) & 0xC0) != 0x80) return false;
    }
    i += static_cast<size_t>(more) + 1;
  }
  return true;
}

VerseText plainVerse(const std::string& raw, const Markup markup, const Encoding encoding) {
  // Converted only when it has to be: a verse's markup can be 40 KB, and a
  // copy of it is memory the X4 does not have to spare.
  const bool asIs = encoding == Encoding::Utf8 && validUtf8(raw);
  std::string converted;
  if (!asIs) converted = latin1ToUtf8(raw);
  const std::string& source = asIs ? raw : converted;
  VerseText result;
  if (markup == Markup::Plain) {
    result.text = tidy(source);
    return result;
  }
  const bool lowercase = markup != Markup::Gbf;
  std::string text;
  std::string heading;
  int skip = 0;  // depth inside notes and variant readings
  bool inTitle = false;
  int caps = 0;  // depth inside the divine name
  size_t i = 0;
  while (i < source.size()) {
    const char c = source[i];
    if (c == '<') {
      const size_t close = source.find('>', i + 1);
      if (close == std::string::npos) break;
      const Tag tag = readTag(source.substr(i + 1, close - i - 1), lowercase);
      i = close + 1;
      if (skip > 0) {
        if (endsSkip(tag, markup))
          --skip;
        else if (skipsContent(tag, markup) && !tag.selfClosing && !tag.closing)
          ++skip;
        continue;
      }
      if (skipsContent(tag, markup) && !tag.closing && !tag.selfClosing) {
        skip = 1;
        continue;
      }
      if (startsTitle(tag, markup)) {
        inTitle = true;
        if (!heading.empty()) heading.push_back(' ');
        continue;
      }
      if (endsTitle(tag, markup)) {
        inTitle = false;
        continue;
      }
      if (markup != Markup::Gbf && tag.name == "divinename") {
        caps += tag.closing ? -1 : (tag.selfClosing ? 0 : 1);
        if (caps < 0) caps = 0;
        continue;
      }
      // Line and paragraph breaks become a space; the reader runs a verse as
      // one paragraph.
      (inTitle ? heading : text).push_back(' ');
      continue;
    }
    if (skip > 0) {
      ++i;
      continue;
    }
    std::string& out = inTitle ? heading : text;
    if (c == '&') {
      const size_t semi = source.find(';', i + 1);
      if (semi != std::string::npos && semi - i <= 10) {
        appendEntity(out, source.substr(i + 1, semi - i - 1));
        i = semi + 1;
        continue;
      }
    }
    put(out, c, caps > 0);
    ++i;
  }
  result.text = tidy(text);
  result.heading = tidy(heading);
  return result;
}

void ChapterWords::add(void* context, const int entry, std::string& raw) {
  auto* words = static_cast<ChapterWords*>(context);
  if (entry < 0 || static_cast<size_t>(entry) >= words->entries.size()) return;
  words->entries[static_cast<size_t>(entry)] = plainVerse(raw, words->markup, words->encoding);
}

ChapterDoc layoutChapter(const ChapterWords& words) {
  ChapterDoc doc;
  const size_t count = words.entries.size();
  doc.verseStart.assign(count == 0 ? 1 : count, 0);
  if (count == 0) return doc;
  // The chapter's own heading entry, if the module has one.
  const VerseText& top = words.entries[0];
  std::string title = top.heading;
  if (!top.text.empty()) title += (title.empty() ? "" : " ") + top.text;
  if (!title.empty()) doc.text += title + "\n";
  for (size_t v = 1; v < count; ++v) {
    const VerseText& verse = words.entries[v];
    if (!verse.heading.empty()) {
      if (!doc.text.empty()) doc.text += "\n";
      doc.text += verse.heading + "\n";
    }
    doc.verseStart[v] = static_cast<uint32_t>(doc.text.size());
    if (verse.text.empty()) continue;
    ++doc.versesWithText;
    doc.text += std::to_string(v) + "  " + verse.text + "\n";
  }
  // A verse left out has the start recorded before it was skipped, which is
  // where the next verse with text (or its title) begins.
  if (!doc.text.empty() && doc.text.back() == '\n') doc.text.pop_back();
  return doc;
}

}  // namespace bible
