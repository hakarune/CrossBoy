#pragma once

// Reading Quest's pictures and words, read from the card instead of flash.
//
// CrossNext compiles about 60 KB of saga covers, 150 KB of keepsakes, 10 KB of
// action icons and 120 KB of English text into the firmware. CrossRetro's app
// slot cannot spare that, so tools_local/quest/pack_sd.py writes them to
// /apps/reading-adventure-v2/crossretro-art.bin and text-<lang>.bin, and the
// activity reads both whole into PSRAM when it opens (about 340 KB of the 8 MB)
// and frees them when it closes. Drawing never touches the card.
//
// The file formats are parsed by questcard::parseArt / questtext::parseText,
// which take bytes and nothing else, so host-tests/quest runs the same checks
// the device does against a pack built by the tool.

#include "QuestCardFormat.h"

namespace questcard {

inline constexpr const char* kArtPath = "/apps/reading-adventure-v2/crossretro-art.bin";

// Reads the file into PSRAM. Safe to call again; true once loaded.
bool loadArt();
void releaseArt();
bool artLoaded();

// 176x112, two bits a pixel, or nullptr before loadArt().
const uint8_t* cover(unsigned index);
// A 1-bit keepsake or action icon. Before loadArt() it is 0x0, which draws
// nothing.
const freeink::Icon& keepsake(unsigned index);
const freeink::Icon& action(unsigned index);

}  // namespace questcard
