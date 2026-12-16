#pragma once

// The interpreter's whole view of the outside: a text sink with the two column
// controls MS BASIC's PRINT has. No Arduino, no renderer, no storage: the host
// test captures into strings, the device draws into a Terminal. This is what
// keeps the interpreter freestanding and therefore testable.

namespace basic {

class BasicIo {
 public:
  virtual ~BasicIo() = default;
  // Raw text, cursor advancing by the text's length. '\n' ends the line.
  virtual void write(const char* s) = 0;
  // End the current line; the next write starts a fresh one.
  virtual void newline() = 0;
  // TAB(n): advance to column n, 1-based, never backwards.
  virtual void tab(int col) = 0;
  // SPC(n): n spaces from where the cursor is.
  virtual void spc(int n) = 0;
  // The cursor's 0-based column, so errorAt can break a half-printed line.
  virtual int col() const = 0;
  // CHAIN "NAME": the source of the named program, allocated through
  // basic::allocBytes and freed by the interpreter, or nullptr when there is
  // no such program (the interpreter then ends the run, the way returning to
  // the RSTS demo menu ended a chained game). The device reads it from the
  // BASIC folder on the card; the host tests leave it null.
  virtual const char* chainProgram(const char* name) { return nullptr; }
};

}  // namespace basic
