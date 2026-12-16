#pragma once

#include <cstddef>

#include "BasicIo.h"

namespace basic {

// A fixed-width text terminal with a scrollback ring: what MS BASIC's screen
// was. Freestanding -- no renderer, no allocation -- so the host test can drive
// it and read the lines straight back.
//
// Lines are committed when they end (a '\n' or a wrap at kCols) and move into
// a ring of kLines; the oldest falls off when it is full. `count()` and
// `line()` give the committed history, `current()` the line still being typed.
// The device draws the last visible rows of the ring plus the current line;
// scrolling a finished run means walking back over `line()`.
class Terminal final : public BasicIo {
 public:
  static constexpr int kCols = 40;
  static constexpr int kLines = 120;     // scrollback capacity
  static constexpr int kZoneWidth = 14;  // MS BASIC's comma print zones

  void clear();

  void write(const char* s) override;
  void tab(int col) override;
  void spc(int n) override;
  void newline();

  // Committed lines, oldest first. i in [0, count()).
  int count() const { return lineCount_; }
  const char* line(int i) const;
  // The line still being typed.
  const char* current() const { return cur_; }
  int currentLen() const { return curLen_; }
  // Cursor column, 0-based, within the current line.
  int col() const { return curLen_; }

  // CHAIN: the host reads the named program off storage; null means it is
  // not there. A plain function pointer plus context, per the interpreter's
  // no-std::function rule. The returned buffer belongs to the interpreter.
  using ChainFn = const char* (*)(void* ctx, const char* name);
  void setChainSource(ChainFn fn, void* ctx) {
    chainFn_ = fn;
    chainCtx_ = ctx;
  }
  const char* chainProgram(const char* name) override {
    return chainFn_ != nullptr ? chainFn_(chainCtx_, name) : nullptr;
  }

 private:
  void commit();
  void put(char c);

  ChainFn chainFn_ = nullptr;
  void* chainCtx_ = nullptr;
  char lines_[kLines][kCols + 1];
  int head_ = 0;  // ring index of the oldest retained line
  int lineCount_ = 0;
  char cur_[kCols + 1];
  int curLen_ = 0;
};

}  // namespace basic
