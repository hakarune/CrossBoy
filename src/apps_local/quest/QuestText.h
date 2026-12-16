#pragma once

// Reading Quest's own string table, read from the card.
//
// CrossNext keeps the Quest's ~2,850 strings in the firmware's I18n tables.
// CrossRetro's tables hold a uint16_t offset per string per language (35 of
// them) and cap a language at 64 KB, and the Quest's English alone is 115 KB,
// so the strings live in /apps/reading-adventure-v2/text-<bcp47>.bin instead
// (tools_local/quest/pack_sd.py). Include this header LAST in a Quest file: it
// redefines tr() and I18N so CrossNext's sources compile unchanged, and a
// CrossRetro header that used tr() after it would look in the wrong table.

#include <I18n.h>

#include "QuestCardFormat.h"

namespace questtext {

inline constexpr const char* kFolder = "/apps/reading-adventure-v2/";

// Loads text-<language>.bin for the reader's language, falling back to
// text-en.bin. True once a pack is loaded.
bool load();
void release();
bool loaded();

// The string, or "" before load(). The pointer refers to a shared per-call
// buffer: use it before the next get() call.
const char* get(QStr id);
// True when the last load attempt failed on allocation rather than a missing
// or invalid file.
bool memoryError();

struct Facade {
  const char* get(QStr id) const { return questtext::get(id); }
  Language getLanguage() const { return I18n::getInstance().getLanguage(); }
};

}  // namespace questtext

#undef tr
#define tr(id) questtext::get(QStr::id)
#undef I18N
#define I18N (questtext::Facade{})
