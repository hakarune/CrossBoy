#pragma once

// The built-in programs: four short demos written for this app, so the shelf
// works with an empty SD card. None of them are from a book; type-in listings
// from BASIC Computer Games and their kind are copyrighted, so everything
// here is original.
//
// Freestanding: plain text and names, no storage, no renderer.

namespace basic {

struct DemoProgram {
  const char* name;   // what the picker row says
  const char* title;  // the terminal's header while it runs
  const char* source;
};

// Count of demo programs, and the array. The Activity appends the card's
// .bas files before these, so the demos are always reachable.
int demoCount();
const DemoProgram& demoAt(int i);

}  // namespace basic
