#pragma once

// Hangman on screen. Freestanding builders over plain models.

#include "../ui/ToyboxScreen.h"
#include "HangmanCore.h"
#include "HangmanFlow.h"
#include "HangmanWords.h"

namespace hmui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionCategoryRow = 1,
  ActionHowToNext = 2,
  ActionAgain = 3,
  ActionDone = 4,
};

struct CategoryRow {
  const char* name = nullptr;
  int words = 0;
  bool builtIn = false;
};

struct CategoriesModel {
  const CategoryRow* rows = nullptr;
  int count = 0;
  int selected = -1;
  hangman::Record record;
  // True when `/Games/hangman/` held nothing usable, so the list is the
  // built-in category alone. The screen says so rather than leaving the player
  // to wonder whether their card was read.
  bool fallback = false;
};

struct HowToModel {
  int page = 0;
};

struct BoardModel {
  hangman::Game game{};
  const char* category = nullptr;
};

struct ResultModel {
  hangman::Game game{};
  hangman::Outcome outcome = hangman::Outcome::Lost;
  const char* category = nullptr;
  hangman::Record record;
};

// The keyboard is TWENTY-SIX keys against a twenty-four slot interaction
// buffer, so it is hit-tested arithmetically from the geometry that drew it
// rather than registered key by key. That is Connect Four's answer for its
// forty-two cells, and the rule it keeps is the one that matters: the inverse
// below and the rect above are the same arithmetic, so a tap lands on the key
// the player is looking at by construction. `host-tests/ui` walks every pixel
// region of every key through both.
//
// The alternative was raising toybox::kMaxInteractions past 26 for one screen,
// or the renderer-bound search keyboard -- which carries Shift, symbols and GO,
// has no per-key disabled state, and could not be host-tested at all. PLAN.md
// allows a 26-key grid for exactly this reason.
constexpr int kKeys = hangman::kAlphabet;

// Key `index` (0 = A) as a rect.
fui::Rect keyRect(const fui::DeviceContext& device, int index);
// Which key a tap falls on, or -1.
int keyAt(const fui::DeviceContext& device, int x, int y);
// The whole keyboard's bounding box, for the layout above it.
fui::Rect keyboardRect(const fui::DeviceContext& device);

void buildCategories(toybox::Screen& screen, const CategoriesModel& model);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);

int howToPages();

}  // namespace hmui
