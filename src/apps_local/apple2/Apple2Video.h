#pragma once

// The Apple II's picture, as one bit per dot. Written for CrossRetro
// (GPL-3.0-or-later).
//
// 280x192, 35 bytes a row, the leftmost dot in each byte's top bit; a set bit
// is a lit dot, which the activity draws as INK, so the panel shows dark text
// on paper the way the reader does, not the monitor's green on black.
//
// Text is drawn with this file's own 5x7 font, not Apple's character ROM (which
// is copyrighted and which nobody should have to dump to read a screen).
// Inverse characters are drawn inverse; flashing ones are drawn inverse too,
// steadily, because a panel that refreshes a few times a second cannot blink.
// Lo-res colours become ordered-dither greys by brightness. Hi-res is drawn as
// its dots, colour ignored: on a black-and-white panel that is the honest
// picture, and it is what the monochrome monitors of the day showed.

#include <cstddef>
#include <cstdint>

namespace apple2 {

class Machine;

namespace video {

constexpr int kWidth = 280;
constexpr int kHeight = 192;
constexpr int kRowBytes = kWidth / 8;  // 35
constexpr size_t kFrameBytes = static_cast<size_t>(kRowBytes) * kHeight;

// The address of text row 0..23 on a page (0x400 or 0x800).
uint16_t textRowAddress(int row, bool page2);
// The address of hi-res line 0..191 on a page (0x2000 or 0x4000).
uint16_t hiresRowAddress(int line, bool page2);

// A character's 5x7 glyph: seven rows, bit 4 the leftmost of five dots.
// `code` is the screen byte; only its low six bits pick the glyph.
const uint8_t* glyph(uint8_t code);

// Draws the whole frame the switches select. `out` is kFrameBytes.
void render(const Machine& machine, uint8_t* out);

// Low-level pieces, exposed for the host tests and for render() itself.
// Each takes the 48KB of main RAM.
void renderText(const uint8_t* ram, bool page2, int firstRow, uint8_t* out);
void renderLores(const uint8_t* ram, bool page2, int lastRow, uint8_t* out);
void renderHires(const uint8_t* ram, bool page2, int lastLine, uint8_t* out);

inline bool dotAt(const uint8_t* frame, const int x, const int y) {
  return (frame[y * kRowBytes + (x >> 3)] & (0x80u >> (x & 7))) != 0;
}

}  // namespace video
}  // namespace apple2
