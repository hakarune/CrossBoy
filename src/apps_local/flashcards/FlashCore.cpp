#include "FlashCore.h"

#include <Epub/htmlEntities.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace flash {

namespace {

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
bool alpha(const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool digit(const char c) { return c >= '0' && c <= '9'; }

// Case-insensitive compare of `n` bytes against a NUL-terminated literal.
bool same(const char* a, const size_t n, const char* b) {
  if (std::strlen(b) != n) return false;
  for (size_t i = 0; i < n; ++i) {
    if (lower(a[i]) != b[i]) return false;
  }
  return true;
}

bool sameText(const char* a, const char* b) { return same(a, std::strlen(a), b); }

const char* extensionOf(const char* name) {
  const char* dot = std::strrchr(name, '.');
  return dot != nullptr && dot != name ? dot : nullptr;
}

void put(uint8_t* p, const uint64_t v, const int n) {
  for (int k = 0; k < n; ++k) p[k] = static_cast<uint8_t>(v >> (8 * k));
}

void putFloat(uint8_t* p, const float v) { std::memcpy(p, &v, sizeof(v)); }

int32_t readI32(const uint8_t* p) {
  int32_t v;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

// Appends with a bound; false when the text would not fit with its NUL.
struct Writer {
  char* out;
  size_t capacity;
  size_t at = 0;
  bool text(const char* s, const size_t n) {
    if (n >= capacity - at) return false;
    std::memcpy(out + at, s, n);
    at += n;
    out[at] = '\0';
    return true;
  }
  bool text(const char* s) { return text(s, std::strlen(s)); }
  char last() const { return at > 0 ? out[at - 1] : '\0'; }
  bool line() {
    while (at > 0 && out[at - 1] == ' ') out[--at] = '\0';
    return at == 0 || out[at - 1] == '\n' || text("\n");
  }
};

// ---- TeX, as text. The device does not typeset; it shows a readable
// equivalent, which is what CrossNext's card does too.
bool math(const char*& s, Writer& w, const int depth, const bool group = false) {
  if (depth > 8) return false;
  while (*s != '\0') {
    if (*s == '}') {
      ++s;
      if (group) return true;
      continue;
    }
    if (*s == '{') {
      ++s;
      if (!math(s, w, depth + 1, true)) return false;
      continue;
    }
    if (*s == '^' || *s == '_') {
      if (!w.text(s++, 1)) return false;
      if (*s == '{') {
        ++s;
        if (!w.text("(") || !math(s, w, depth + 1, true) || !w.text(")")) return false;
      }
      continue;
    }
    if (*s == '\\') {
      ++s;
      const char* command = s;
      while (alpha(*s)) ++s;
      const size_t n = static_cast<size_t>(s - command);
      if (n == 0) {
        if (*s == '\\') {
          ++s;
          if (!w.line()) return false;
        } else if (*s == ',' || *s == ';' || *s == '!') {
          ++s;
          if (!w.text(" ")) return false;
        } else if (*s != '\0' && !w.text(s++, 1)) {
          return false;
        }
        continue;
      }
      if (same(command, n, "frac") || same(command, n, "dfrac") || same(command, n, "sqrt")) {
        const bool root = same(command, n, "sqrt");
        while (*s == ' ') ++s;
        if (*s != '{') return false;
        ++s;
        if (!w.text(root ? "sqrt(" : "(") || !math(s, w, depth + 1, true)) return false;
        if (root) {
          if (!w.text(")")) return false;
          continue;
        }
        while (*s == ' ') ++s;
        if (*s != '{') return false;
        ++s;
        if (!w.text(")/(") || !math(s, w, depth + 1, true) || !w.text(")")) return false;
        continue;
      }
      if (same(command, n, "begin") || same(command, n, "end")) {
        if (*s == '{') {
          while (*s != '\0' && *s != '}') ++s;
          if (*s != '\0') ++s;
        }
        continue;
      }
      static constexpr const char* kStyles[] = {"textbf", "mathbf", "mathrm", "text", "emph", "left", "right"};
      bool style = false;
      for (const char* name : kStyles) style = style || same(command, n, name);
      if (style) continue;
      struct Symbol {
        const char* from;
        const char* to;
      };
      static constexpr Symbol kSymbols[] = {{"rightarrow", " -> "}, {"leftarrow", " <- "}, {"cdot", " * "},
                                            {"times", " x "},       {"approx", " ~= "},    {"pm", " +/- "},
                                            {"infty", "infinity"},  {"newline", "\n"}};
      bool known = false;
      for (const Symbol& symbol : kSymbols) {
        if (same(command, n, symbol.from)) {
          if (!w.text(symbol.to)) return false;
          known = true;
          break;
        }
      }
      // Greek letters and anything else read fine as their own name.
      if (!known && (!w.text(command, n) || !w.text(" "))) return false;
      continue;
    }
    if (*s == '&') {
      ++s;
      if (!w.text(" | ")) return false;
    } else if (!w.text(s++, 1)) {
      return false;
    }
  }
  return true;
}

// Renders [begin, end) as math into `w`. The source is copied to the tail of
// the output first, because `begin` may point into the same buffer's future.
bool renderMath(const char* begin, const char* end, Writer& w) {
  const size_t n = static_cast<size_t>(end - begin);
  if (n + 1 >= w.capacity - w.at) return false;
  char* scratch = w.out + w.capacity - n - 1;
  std::memmove(scratch, begin, n);
  scratch[n] = '\0';
  const char* expression = scratch;
  Writer bounded{w.out, static_cast<size_t>(scratch - w.out), w.at};
  if (!math(expression, bounded, 0)) return false;
  w.at = bounded.at;
  return true;
}

void utf8(unsigned long code, char* out, size_t& n) {
  n = 0;
  if (code < 0x80) {
    out[n++] = static_cast<char>(code);
  } else if (code < 0x800) {
    out[n++] = static_cast<char>(0xC0 | (code >> 6));
    out[n++] = static_cast<char>(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    out[n++] = static_cast<char>(0xE0 | (code >> 12));
    out[n++] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out[n++] = static_cast<char>(0x80 | (code & 0x3F));
  } else {
    out[n++] = static_cast<char>(0xF0 | (code >> 18));
    out[n++] = static_cast<char>(0x80 | ((code >> 12) & 0x3F));
    out[n++] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out[n++] = static_cast<char>(0x80 | (code & 0x3F));
  }
}

bool entity(const char*& s, Writer& w) {
  const char* end = s + 1;
  while (*end != '\0' && *end != ';' && end - s < 32) ++end;
  if (*end != ';') return w.text(s++, 1);
  const size_t length = static_cast<size_t>(end - s + 1);
  if (s[1] == '#') {
    const bool hex = s[2] == 'x' || s[2] == 'X';
    char* stop = nullptr;
    const unsigned long code = std::strtoul(s + (hex ? 3 : 2), &stop, hex ? 16 : 10);
    if (stop == end && code != 0 && code <= 0x10FFFF && !(code >= 0xD800 && code <= 0xDFFF)) {
      char bytes[4];
      size_t n = 0;
      utf8(code, bytes, n);
      s = end + 1;
      return w.text(bytes, n);
    }
  }
  if (same(s, length, "&nbsp;")) {
    // Collapsed like any other space: Anki's editor pads with these freely.
    s = end + 1;
    return w.at == 0 || w.last() == ' ' || w.last() == '\n' || w.text(" ");
  }
  const char* value = lookupHtmlEntity(s, length);
  if (value == nullptr) return w.text(s++, 1);
  s = end + 1;
  return w.text(value);
}

// Longest prefix of `text` within `limit` bytes that ends on a UTF-8 boundary.
size_t utf8Prefix(const char* text, size_t limit) {
  const size_t length = std::strlen(text);
  if (length <= limit) return length;
  while (limit > 0 && (static_cast<uint8_t>(text[limit]) & 0xC0) == 0x80) --limit;
  return limit;
}

}  // namespace

SourceKind sourceKind(const char* fileName) {
  if (fileName == nullptr || fileName[0] == '.') return SourceKind::None;
  const char* ext = extensionOf(fileName);
  if (ext == nullptr) return SourceKind::None;
  if (sameText(ext, ".apkg") || sameText(ext, ".colpkg")) return SourceKind::AnkiPackage;
  if (sameText(ext, ".anki2") || sameText(ext, ".anki21")) return SourceKind::AnkiDatabase;
  if (sameText(ext, ".csv") || sameText(ext, ".tsv") || sameText(ext, ".txt")) return SourceKind::Text;
  return SourceKind::None;
}

void titleFromFileName(const char* fileName, char* out, const size_t capacity) {
  if (capacity == 0) return;
  const char* ext = extensionOf(fileName);
  size_t n = ext != nullptr ? static_cast<size_t>(ext - fileName) : std::strlen(fileName);
  if (n >= capacity) n = utf8Prefix(fileName, capacity - 1);
  for (size_t i = 0; i < n; ++i) out[i] = fileName[i] == '_' ? ' ' : fileName[i];
  out[n] = '\0';
}

void slugify(const char* title, char* out, const size_t capacity) {
  if (capacity == 0) return;
  size_t at = 0;
  bool dash = false;
  for (const char* c = title; *c != '\0' && at + 1 < capacity; ++c) {
    const char l = lower(*c);
    if ((l >= 'a' && l <= 'z') || digit(l)) {
      if (dash && at > 0 && at + 2 < capacity) out[at++] = '-';
      dash = false;
      out[at++] = l;
    } else {
      dash = true;
    }
  }
  out[at] = '\0';
  if (at == 0) std::snprintf(out, capacity, "deck");
}

// ---------------------------------------------------------------- CSV

void CsvReader::put(const char c) {
  if (at_ + 1 < capacity_) {
    buffer_[at_++] = c;
  } else {
    tooLong_ = true;
  }
}

void CsvReader::reset() {
  at_ = 0;
  fields_ = 1;
  any_ = false;
  tooLong_ = false;
  brokenQuote_ = false;
  state_ = State::Field;
}

bool CsvReader::feed(const char c) {
  if (ready_) {
    ready_ = false;
    reset();
  }
  any_ = true;
  if (state_ == State::Quoted) {
    if (c == '"') {
      state_ = State::QuoteEnd;
    } else {
      put(c);
    }
    return false;
  }
  if (state_ == State::QuoteEnd) {
    state_ = State::Field;
    if (c == '"') {
      // A doubled quote inside a quoted field is one quote.
      state_ = State::Quoted;
      put('"');
      return false;
    }
  } else if (c == '"' && (at_ == 0 || buffer_[at_ - 1] == 31)) {
    state_ = State::Quoted;
    return false;
  }
  if (c == '\n') {
    ready_ = true;
    return true;
  }
  if (c == '\r') return false;
  if (separator_ == 0 && (c == '\t' || c == ',' || c == ';') && !(at_ > 0 && buffer_[0] == '#')) separator_ = c;
  if (separator_ != 0 && c == separator_) {
    put(31);
    ++fields_;
    return false;
  }
  put(c);
  return false;
}

bool CsvReader::finish() {
  if (ready_ || !any_) return false;
  if (state_ == State::Quoted) brokenQuote_ = true;
  ready_ = true;
  return true;
}

bool CsvReader::row(const char*& front, const char*& back) {
  if (!ready_) return false;
  buffer_[at_] = '\0';
  if (buffer_[0] == '#') {
    if (std::strncmp(buffer_, "#separator:", 11) == 0) {
      const char* name = buffer_ + 11;
      if (sameText(name, "tab")) separator_ = '\t';
      if (sameText(name, "comma")) separator_ = ',';
      if (sameText(name, "semicolon")) separator_ = ';';
    }
    return false;
  }
  if (tooLong_ || brokenQuote_ || state_ == State::Quoted || fields_ < 2) return false;
  char* split = std::strchr(buffer_, 31);
  if (split == nullptr) return false;
  *split++ = '\0';
  if (char* end = std::strchr(split, 31)) *end = '\0';
  if ((sameText(buffer_, "front") && sameText(split, "back")) ||
      (sameText(buffer_, "question") && sameText(split, "answer"))) {
    return false;
  }
  front = buffer_;
  back = split;
  return true;
}

// ---------------------------------------------------------------- card text

bool plainText(const char* source, char* out, const size_t capacity) {
  if (source == nullptr || out == nullptr || capacity == 0) return false;
  out[0] = '\0';
  Writer w{out, capacity};
  uint16_t lists[8] = {};
  int level = 0;
  const char* s = source;
  while (*s != '\0') {
    if (*s == '<') {
      const char* begin = s + 1;
      const bool closing = *begin == '/';
      if (closing) ++begin;
      const char* name = begin;
      while (alpha(*begin) || digit(*begin)) ++begin;
      const size_t n = static_cast<size_t>(begin - name);
      // Skip to the tag's end, past quoted attribute values that may hold '>'.
      const char* end = begin;
      char quote = 0;
      while (*end != '\0') {
        if (quote != 0) {
          if (*end == quote) quote = 0;
        } else if (*end == '\'' || *end == '"') {
          quote = *end;
        } else if (*end == '>') {
          break;
        }
        ++end;
      }
      if (*end == '\0') return false;
      s = end + 1;
      if (same(name, n, "script") || same(name, n, "style")) {
        if (!closing) {
          while (*s != '\0' && !(s[0] == '<' && s[1] == '/')) ++s;
        }
        continue;
      }
      const bool list = same(name, n, "ol") || same(name, n, "ul");
      const bool block = same(name, n, "br") || same(name, n, "p") || same(name, n, "div") || same(name, n, "li") ||
                         same(name, n, "hr") || same(name, n, "tr") || same(name, n, "h1") || same(name, n, "h2") ||
                         same(name, n, "h3");
      if (list) {
        if (!w.line()) return false;
        if (closing) {
          if (level > 0) --level;
        } else if (level < 8) {
          lists[level++] = same(name, n, "ol") ? 1 : 0;
        }
      } else if (block) {
        if (!w.line()) return false;
        if (same(name, n, "li") && !closing) {
          char number[16];  // "4294967295. " is 12 characters plus the NUL
          if (level > 0 && lists[level - 1] > 0) {
            std::snprintf(number, sizeof(number), "%u. ", static_cast<unsigned>(lists[level - 1]++));
          } else {
            std::snprintf(number, sizeof(number), "- ");
          }
          if (!w.text(number)) return false;
        }
      } else if ((same(name, n, "td") || same(name, n, "th")) && !closing && w.at > 0 && w.last() != '\n') {
        if (!w.text(" | ")) return false;
      } else if (same(name, n, "sup") || same(name, n, "sub")) {
        if (!w.text(closing ? ")" : (same(name, n, "sup") ? "^(" : "_("))) return false;
      }
      continue;
    }
    if (std::strncmp(s, "[sound:", 7) == 0) {
      if (const char* end = std::strchr(s, ']')) {
        s = end + 1;
        continue;
      }
    }
    if (std::strncmp(s, "[latex]", 7) == 0 || std::strncmp(s, "[$]", 3) == 0 || std::strncmp(s, "[$$]", 4) == 0) {
      const bool latex = s[1] == 'l';
      const char* close = latex ? "[/latex]" : (s[2] == '$' ? "[/$$]" : "[/$]");
      const char* begin = s + (latex ? 7 : (s[2] == '$' ? 4 : 3));
      const char* end = std::strstr(begin, close);
      if (end != nullptr) {
        if (!renderMath(begin, end, w)) return false;
        s = end + std::strlen(close);
        continue;
      }
    }
    if (*s == '\\' && (s[1] == '(' || s[1] == '[')) {
      const char close[] = {'\\', s[1] == '(' ? ')' : ']', '\0'};
      const char* end = std::strstr(s + 2, close);
      if (end != nullptr) {
        if (!renderMath(s + 2, end, w)) return false;
        s = end + 2;
        continue;
      }
    }
    if (*s == '&') {
      if (!entity(s, w)) return false;
      continue;
    }
    if (*s == '\r' || *s == '\n' || *s == '\t' || *s == ' ') {
      ++s;
      if (w.at > 0 && w.last() != ' ' && w.last() != '\n' && !w.text(" ")) return false;
      continue;
    }
    if (!w.text(s++, 1)) return false;
  }
  while (w.at > 0 && (w.last() == ' ' || w.last() == '\n')) out[--w.at] = '\0';
  return true;
}

bool clozeFace(const char* source, const unsigned ordinal, const bool reveal, char* out, const size_t capacity) {
  if (capacity == 0) return false;
  Writer w{out, capacity};
  out[0] = '\0';
  for (const char* s = source; *s != '\0';) {
    if (std::strncmp(s, "{{c", 3) == 0) {
      char* afterNumber = nullptr;
      const unsigned long number = std::strtoul(s + 3, &afterNumber, 10);
      if (afterNumber != nullptr && afterNumber != s + 3 && afterNumber[0] == ':' && afterNumber[1] == ':') {
        const char* content = afterNumber + 2;
        const char* end = std::strstr(content, "}}");
        if (end == nullptr) return false;
        const char* nested = std::strstr(content, "{{");
        if (nested != nullptr && nested < end) return false;
        const char* hint = std::strstr(content, "::");
        if (hint != nullptr && hint > end) hint = nullptr;
        if (reveal || number != ordinal) {
          if (!w.text(content, static_cast<size_t>((hint != nullptr ? hint : end) - content))) return false;
        } else if (!w.text("[") ||
                   !w.text(hint != nullptr ? hint + 2 : "...",
                           hint != nullptr ? static_cast<size_t>(end - hint - 2) : 3) ||
                   !w.text("]")) {
          return false;
        }
        s = end + 2;
        continue;
      }
    }
    if (!w.text(s++, 1)) return false;
  }
  return true;
}

bool ankiFaces(char* fields, const int64_t ordinal, char* front, char* back, const size_t faceCapacity, char* scratch,
               const size_t scratchCapacity) {
  front[0] = back[0] = '\0';
  char* split = std::strchr(fields, 31);
  if (split == nullptr) return false;
  // Image occlusion notes are an id, a mask and an image; there is nothing to
  // show without the picture, and pictures are not imported.
  unsigned separators = 0;
  for (const char* c = fields; *c != '\0'; ++c) separators += *c == 31 ? 1u : 0u;
  const size_t idLength = static_cast<size_t>(split - fields);
  if (separators >= 4 && idLength > 36 && std::strspn(fields, "0123456789abcdef") == 32 &&
      (std::strncmp(fields + 32, "-ao-", 4) == 0 || std::strncmp(fields + 32, "-oa-", 4) == 0)) {
    return false;
  }
  *split++ = '\0';
  if (char* end = std::strchr(split, 31)) *end = '\0';

  if (std::strstr(fields, "{{c") != nullptr) {
    // Cloze: the question hides this card's hole; the answer fills it and
    // keeps the note's second field (Back Extra) under it.
    const unsigned hole = static_cast<unsigned>(ordinal + 1);
    if (!clozeFace(fields, hole, true, scratch, scratchCapacity)) return false;
    const size_t length = std::strlen(scratch);
    const size_t extra = std::strlen(split);
    if (extra > 0) {
      if (length + 4 + extra >= scratchCapacity) return false;
      std::memcpy(scratch + length, "<br>", 4);
      std::memcpy(scratch + length + 4, split, extra + 1);
    }
    if (!plainText(scratch, back, faceCapacity)) return false;
    if (!clozeFace(fields, hole, false, scratch, scratchCapacity) || !plainText(scratch, front, faceCapacity)) {
      return false;
    }
  } else {
    if (!plainText(fields, front, faceCapacity) || !plainText(split, back, faceCapacity)) return false;
    if (ordinal == 1) {
      // The reverse card of a "Basic (and reversed card)" note.
      const size_t n = std::strlen(front) + 1;
      if (n > scratchCapacity) return false;
      std::memcpy(scratch, front, n);
      std::memcpy(front, back, std::strlen(back) + 1);
      std::memcpy(back, scratch, n);
    }
  }
  return front[0] != '\0' && back[0] != '\0';
}

// ---------------------------------------------------------------- deck files

size_t encodeNote(const char* front, const char* back, uint8_t* out, const size_t capacity, bool* shortened) {
  // Eight two-byte lengths plus the sentence's two emphasis bytes.
  constexpr size_t kOverhead = study::kFieldCount * 2 + 2;
  constexpr size_t kText = study::kMaxNoteBytes - kOverhead;
  constexpr size_t kEllipsis = 3;
  size_t frontLength = std::strlen(front);
  size_t backLength = std::strlen(back);
  bool cut = false;
  if (frontLength + backLength > kText) {
    cut = true;
    // Whichever face is shorter keeps all of itself when it can; the other
    // takes the rest. Both are cut when both are long.
    const size_t half = kText / 2;
    size_t frontRoom = frontLength <= half ? frontLength : (backLength <= half ? kText - backLength : half);
    size_t backRoom = kText - frontRoom;
    if (frontLength > frontRoom) frontLength = utf8Prefix(front, frontRoom - kEllipsis);
    if (backLength > backRoom) backLength = utf8Prefix(back, backRoom - kEllipsis);
  }
  if (shortened != nullptr) *shortened = cut;
  const bool frontCut = frontLength < std::strlen(front);
  const bool backCut = backLength < std::strlen(back);
  const size_t total = kOverhead + frontLength + backLength + (frontCut ? kEllipsis : 0) + (backCut ? kEllipsis : 0);
  if (total > capacity) return 0;
  size_t at = 0;
  for (int field = 0; field < study::kFieldCount; ++field) {
    const char* value = "";
    size_t length = 0;
    bool ellipsis = false;
    if (field == static_cast<int>(study::Field::Headword)) {
      value = front;
      length = frontLength;
      ellipsis = frontCut;
    } else if (field == static_cast<int>(study::Field::Meaning)) {
      value = back;
      length = backLength;
      ellipsis = backCut;
    }
    const bool sentence = field == static_cast<int>(study::Field::Sentence);
    put(out + at, length + (ellipsis ? kEllipsis : 0) + (sentence ? 2 : 0), 2);
    at += 2;
    std::memcpy(out + at, value, length);
    at += length;
    if (ellipsis) {
      std::memcpy(out + at, "...", kEllipsis);
      at += kEllipsis;
    }
    if (sentence) {
      out[at++] = 0;
      out[at++] = 0;
    }
  }
  return at;
}

size_t encodeMeta(const char* title, const int64_t nowEpochSeconds, uint8_t* out, const size_t capacity) {
  const size_t nameLength = utf8Prefix(title, 63);
  if (capacity < kMetaHeaderBytes + nameLength) return 0;
  std::memset(out, 0, kMetaHeaderBytes);
  std::memcpy(out, "XSTUDYM", 7);
  put(out + 8, 3, 2);
  for (int n = 0; n < study::kNumParams; ++n) putFloat(out + 12 + n * 4, study::kDefaultParams[n]);
  putFloat(out + 88, 0.9f);
  put(out + 92, 36500, 4);
  put(out + 96, 20, 4);
  put(out + 100, 200, 4);
  // Day zero starts at the rollover hour of the day before the import, so the
  // import day is day one whichever side of 4am it happens on.
  constexpr int64_t kDay = 86400;
  constexpr uint8_t kRollover = 4;
  const int64_t now = nowEpochSeconds > 0 ? nowEpochSeconds : 0;
  const int64_t created = now / kDay * kDay - kDay + kRollover * 3600;
  put(out + 104, static_cast<uint64_t>(created > 0 ? created : 0), 8);
  out[112] = kRollover;
  out[113] = 2;  // learning steps: 1m, 10m
  out[114] = 1;  // relearning steps: 10m
  putFloat(out + 115, 1.0f);
  putFloat(out + 119, 10.0f);
  putFloat(out + 115 + study::kMaxLearningSteps * 4, 10.0f);
  out[163] = static_cast<uint8_t>(nameLength);
  std::memcpy(out + kMetaHeaderBytes, title, nameLength);
  return kMetaHeaderBytes + nameLength;
}

void encodeDeckHeader(const uint32_t count, uint8_t out[kDeckHeaderBytes]) {
  std::memset(out, 0, kDeckHeaderBytes);
  std::memcpy(out, "XSTUDYD", 7);
  put(out + 8, 3, 2);
  out[10] = study::kFieldCount;
  put(out + 12, count, 4);
}

void encodeNewCard(const int64_t id, uint8_t out[study::kCardRecordSize]) {
  std::memset(out, 0, study::kCardRecordSize);
  put(out, static_cast<uint64_t>(id), 8);
  put(out + 20, 0xFFFFFFFFu, 4);  // never reviewed
}

// ---------------------------------------------------------------- the day

void encodeDayCounts(const DayCounts& counts, uint8_t out[kDayCountsBytes]) {
  put(out, static_cast<uint32_t>(counts.day), 4);
  put(out + 4, static_cast<uint32_t>(counts.newDone), 4);
  put(out + 8, static_cast<uint32_t>(counts.reviewsDone), 4);
}

DayCounts decodeDayCounts(const uint8_t* bytes, const size_t length, const int today) {
  DayCounts counts;
  counts.day = today;
  if (bytes == nullptr || length != kDayCountsBytes || readI32(bytes) != today) return counts;
  const int32_t fresh = readI32(bytes + 4);
  const int32_t reviews = readI32(bytes + 8);
  counts.newDone = fresh > 0 ? fresh : 0;
  counts.reviewsDone = reviews > 0 ? reviews : 0;
  return counts;
}

int minuteOfDay(const study::DeckMeta& meta, const int64_t nowEpochSeconds, const int today) {
  const int64_t seconds = nowEpochSeconds - (meta.collectionCreated + static_cast<int64_t>(today) * 86400);
  if (seconds < 0) return 0;
  const int64_t minutes = seconds / 60;
  return minutes > 1439 ? 1439 : static_cast<int>(minutes);
}

// ---------------------------------------------------------------- the queue

Counts buildQueue(CardSource& cards, const study::DeckMeta& meta, const DayCounts& used, const int today,
                  const int minute, Queue& queue) {
  queue.count = 0;
  queue.position = 0;
  queue.learningCount = 0;
  Counts counts;
  counts.total = cards.count();
  const int reviewLeft = meta.reviewsPerDay - used.reviewsDone > 0 ? meta.reviewsPerDay - used.reviewsDone : 0;
  const int newLeft = meta.newPerDay - used.newDone > 0 ? meta.newPerDay - used.newDone : 0;
  int due = 0;
  int fresh = 0;
  // Two passes over the same records: reviews first, which is Anki's order
  // and the one that keeps a backlog shrinking, then new cards.
  for (int pass = 0; pass < 2; ++pass) {
    for (int i = 0; i < counts.total; ++i) {
      study::CardState card;
      if (!cards.load(i, card)) break;
      const auto state = static_cast<study::State>(card.state);
      if (state == study::State::Suspended) continue;
      const bool isNew = state == study::State::New;
      if (pass == 0) {
        if (isNew || !study::Scheduler::isDue(card, today, minute)) continue;
        if (due >= reviewLeft) continue;
        ++due;
      } else {
        if (!isNew || fresh >= newLeft) continue;
        ++fresh;
      }
      if (queue.count < kMaxQueue) queue.cards[queue.count++] = static_cast<int32_t>(i);
    }
  }
  counts.due = due;
  counts.fresh = fresh;
  return counts;
}

int takeNext(Queue& queue, const int today, const int minute) {
  int best = -1;
  for (int i = 0; i < queue.learningCount; ++i) {
    const auto& entry = queue.learning[i];
    const bool ripe = entry.dueDay < today || (entry.dueDay == today && entry.dueMinute <= minute);
    if (ripe) {
      best = i;
      break;
    }
  }
  if (best < 0 && queue.position < queue.count) return queue.cards[queue.position++];
  if (best < 0 && queue.learningCount > 0) {
    best = 0;
    for (int i = 1; i < queue.learningCount; ++i) {
      const auto& a = queue.learning[i];
      const auto& b = queue.learning[best];
      if (a.dueDay < b.dueDay || (a.dueDay == b.dueDay && a.dueMinute < b.dueMinute)) best = i;
    }
  }
  if (best < 0) return -1;
  const int index = queue.learning[best].index;
  for (int i = best + 1; i < queue.learningCount; ++i) queue.learning[i - 1] = queue.learning[i];
  --queue.learningCount;
  return index;
}

void requeue(Queue& queue, const int index, const study::Outcome& outcome) {
  if (outcome.delayMinutes <= 0 || queue.learningCount >= kMaxLearning) return;
  auto& entry = queue.learning[queue.learningCount++];
  entry.index = index;
  entry.dueDay = outcome.card.dueDay;
  entry.dueMinute = outcome.card.dueMinute;
}

}  // namespace flash
