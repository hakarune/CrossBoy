#pragma once

// The Apple II app's play screen geometry and touch keyboard. Written for
// CrossRetro (GPL-3.0-or-later).
//
// The X4 Pro has two side keys and a touch panel, and an Apple II program
// wants a keyboard, so the bottom of the portrait screen is one. Pure layout:
// rects, labels and codes, no drawing, so host-tests/apple2 checks every key
// lands on the panel and every tap finds the key under it.
//
// The picture: 280 dots across become 480 pixels by drawing each run of seven
// dots 1,2,2,2,2,2,1 pixels wide. That is exactly 12 a character cell, so the
// 40 text columns fill the width, and the five dots of every glyph come out
// the same width as each other: only the blank edges of a cell are thin.
// Down, each line is drawn twice: 192 becomes 384.

#include <cstdint>

namespace apple2 {
namespace layout {

constexpr int kPanelWidth = 480;
constexpr int kPanelHeight = 800;

constexpr int kPictureTop = 4;
constexpr int kPictureHeight = 384;
constexpr int kStatusTop = kPictureTop + kPictureHeight + 4;  // 392
constexpr int kStatusHeight = 36;
constexpr int kKeyboardTop = kStatusTop + kStatusHeight + 6;  // 434
constexpr int kKeyRows = 5;
constexpr int kKeyGap = 4;

// The MENU button at the right of the status strip.
constexpr int kMenuX = 372;
constexpr int kMenuW = 104;

// Panel x of the left edge of Apple dot `dot` (0..280), and its width.
int dotX(int dot);
int dotWidth(int dot);

}  // namespace layout

namespace kbd {

// Key codes above $7F are the keyboard's own modifiers, never sent.
constexpr uint8_t kCtrl = 0x80;
constexpr uint8_t kSym = 0x81;
constexpr uint8_t kNone = 0x82;

struct Key {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
  const char* label;
  uint8_t code;
};

constexpr int kMaxKeys = 48;

// Fills `out` with the keys of the letter layer or the symbol layer; returns
// how many. Every key is inside the panel and below the status strip.
int build(bool symbols, Key* out, int max);

// The key under (x, y), or null. Keys with kNone are blanks and never hit.
const Key* hit(const Key* keys, int count, int x, int y);

// What pressing `code` sends, given the sticky CTRL state, which it updates:
// CTRL toggles it and sends nothing; the next character goes out as its
// control code and clears it. Returns 0 when nothing should be sent.
uint8_t press(uint8_t code, bool& ctrl);

}  // namespace kbd
}  // namespace apple2
