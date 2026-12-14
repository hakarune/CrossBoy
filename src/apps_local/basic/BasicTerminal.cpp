#include "BasicTerminal.h"

#include <cstring>
#include <cstdio>

namespace basic {

void Terminal::clear() {
  head_ = 0;
  lineCount_ = 0;
  cur_[0] = '\0';
  curLen_ = 0;
}

void Terminal::commit() {
  std::fprintf(stderr, "DBG commit len=%d c0=%02x c1=%02x c2=%02x\n", curLen_, (unsigned)(unsigned char)cur_[0], (unsigned)(unsigned char)cur_[1], (unsigned)(unsigned char)cur_[2]);
  if (lineCount_ < kLines) {
    ++lineCount_;
  } else {
    head_ = (head_ + 1) % kLines;  // the oldest falls off a full ring
  }
  const int slot = (head_ + lineCount_ - 1 + kLines) % kLines;
  std::memcpy(lines_[slot], cur_, static_cast<size_t>(curLen_) + 1);
  cur_[0] = '\0';
  curLen_ = 0;
}

const char* Terminal::line(const int i) const {
  if (i < 0 || i >= lineCount_) return "";
  const int slot = (head_ + i) % kLines;
  return lines_[slot];
}

void Terminal::put(const char c) {
  if (curLen_ >= kCols) commit();  // wrap at the right margin
  cur_[curLen_++] = c;
  cur_[curLen_] = '\0';
}

void Terminal::write(const char* s) {
  if (s == nullptr) return;
  for (const char* p = s; *p != '\0'; ++p) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (c == '\n') {
      newline();
    } else if (c < 0x20 || c >= 0x7F) {
      // This terminal is ASCII: CHR$(...) graphics bytes from another
      // machine's charset have no glyph here and show as a placeholder
      // rather than vanishing, which is the honest failure.
      put('?');
    } else {
      put(*p);
    }
  }
}

void Terminal::newline() { commit(); }

void Terminal::tab(const int col) {
  // TAB(n) is 1-based and never moves backwards.
  if (col < 1) return;
  while (curLen_ < col && curLen_ < kCols) {
    cur_[curLen_++] = ' ';
  }
  cur_[curLen_] = '\0';
}

void Terminal::spc(const int n) {
  for (int i = 0; i < n; ++i) {
    if (curLen_ >= kCols) commit();
    cur_[curLen_++] = ' ';
  }
  cur_[curLen_] = '\0';
}

}  // namespace basic
