#pragma once

// Flashcards' screens: freestanding builders over plain models, like every
// other toybox app, so host-tests/ui can build each one with no device.

#include "../ui/ToyboxScreen.h"

namespace flashui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionRow = 1,       // library row; value is the row index on the page
  ActionStart = 2,     // deck: start reviewing
  ActionDelete = 3,    // deck: ask to delete
  ActionConfirm = 4,   // delete confirmed
  ActionCancel = 5,    // delete cancelled
  ActionReveal = 6,    // card: show the answer
  ActionRate = 7,      // card: value is study::Rating (1..4)
  ActionOk = 8,        // import result / session done
  // The chevron at the left of every header band. Does what the Back key and
  // the edge swipe do on that screen.
  ActionBack = 10,
};

constexpr int kRowsPerPage = 7;

struct LibraryRow {
  const char* label = nullptr;
  // "12 DUE", "DONE" or "IMPORT".
  const char* value = nullptr;
};

struct LibraryModel {
  const LibraryRow* rows = nullptr;  // this page's rows only
  int count = 0;
  int page = 0;
  int pages = 1;
  int dueToday = 0;
  // Over the deck cap, so some were not listed.
  bool truncated = false;
};

struct DeckModel {
  const char* title = nullptr;
  int due = 0;
  int fresh = 0;
  int total = 0;
  int reviewedToday = 0;
  // time() has not been set since the battery went flat. Reviewing would
  // schedule against 1970, so the button is held back and the screen says why.
  bool clockUnset = false;
  bool confirmDelete = false;
  bool unreadable = false;
};

struct CardModel {
  const char* title = nullptr;
  const char* front = nullptr;
  const char* back = nullptr;
  bool revealed = false;
  int remaining = 0;
  // Under each rating button: how long until the card comes back.
  const char* intervals[4] = {};
  // Lines scrolled past on the face being read.
  int scroll = 0;
};

struct ImportModel {
  const char* title = nullptr;
  bool running = true;
  bool failed = false;
  bool saving = false;
  int imported = 0;
  int skipped = 0;
  int shortened = 0;
  const char* error = nullptr;
};

struct DoneModel {
  const char* title = nullptr;
  int reviewed = 0;
};

void buildLibrary(toybox::Screen& screen, const LibraryModel& model);
void buildDeck(toybox::Screen& screen, const DeckModel& model);
// True when the face being read runs past the bottom, so Down has somewhere
// to go.
bool buildCard(toybox::Screen& screen, const CardModel& model);
void buildImport(toybox::Screen& screen, const ImportModel& model);
void buildDone(toybox::Screen& screen, const DoneModel& model);

}  // namespace flashui
