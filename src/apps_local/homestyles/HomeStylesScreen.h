#pragma once

// Home's CrossNext appearances (Carousel, Framed, Carousel 2, Bookshelf) as a
// freestanding builder, so host-tests/ui can draw each one against a fake
// target and tap it. Layouts adapted from CrossNext's Home
// (src/apps_local/home/HomeScreen.cpp, MIT, manuelx900); see
// THIRD-PARTY-NOTICES.md. The device half, which paints covers from the PSRAM
// cover cache and icons from the theme's bitmaps, is
// src/components/CrossNextHomeUi.cpp.
//
// Values follow Home's flat selector: books first (0..bookCount-1), then the
// dock in menu order, so a tapped dock item is exactly the index
// HomeActivity::activateSelection() dispatches, shelf folders (GAMES, APPS)
// included.

#include <FreeInkUI.h>

#include <cstdint>

namespace homestyles {

namespace fui = freeink::ui;

enum class Style : uint8_t { Carousel, Framed, Carousel2, Bookshelf };

constexpr fui::ActionId kSelect = 1;
// Carousel arrows and side covers: step the book on the card, do not open it.
constexpr int16_t kPreviousBook = -2;
constexpr int16_t kNextBook = -3;
constexpr int kMaxBooks = 7;
constexpr int kMaxDock = 8;
constexpr int kShelfColumns = 3;
constexpr int kShelfRows = 2;
constexpr int kShelfBooks = kShelfColumns * kShelfRows;

enum class DockIcon : uint8_t { Files, Library, Plugins, Opds, Transfer, Settings, Games, Apps };

struct DockItem {
  const char* label = "";  // Framed's list rows
  const char* brief = "";  // under a dock icon
  DockIcon icon = DockIcon::Files;
};

struct Book {
  const char* title = "";
  const char* author = "";
  int progress = -1;  // percent, -1 when never opened
};

using CoverPainter = void (*)(fui::DrawTarget& target, fui::Rect rect, int book, void* user);
using IconPainter = void (*)(fui::DrawTarget& target, fui::Rect rect, DockIcon icon, bool inverted, void* user);

struct Model {
  Style style = Style::Carousel;
  const Book* books = nullptr;
  int bookCount = 0;
  const DockItem* dock = nullptr;
  int dockCount = 0;
  int selected = 0;  // flat selector index
  int focus = 0;     // the book on the card (carousel styles)
  const char* continueLabel = "";
  const char* emptyTitle = "";
  const char* emptyHelp = "";
  const char* shelfTitle = "";
  fui::FontId titleFont = 2, bodyFont = 1, smallFont = 0;
  CoverPainter cover = nullptr;
  IconPainter icon = nullptr;
  void* user = nullptr;
};

struct Layout {
  fui::Rect card{}, badge{}, previous{}, next{}, cover{}, sides[2]{};
  fui::Rect title{}, author{}, progress{}, dots{}, heading{}, strip{};
  fui::Rect dock[kMaxDock]{};
  fui::Rect shelf[kShelfBooks]{};
  int dockCount = 0;
  int shelfCount = 0;
  // Height every cover thumb is generated at (the largest cover drawn).
  int coverHeight = 0;
};

// The book on the card for a selector index: the selected book, or `last`
// while the selection is in the dock.
int focusFor(int selected, int bookCount, int last);
// The book a carousel arrow lands on, wrapping.
int stepBook(int focus, int bookCount, int direction);

Layout layout(const fui::DrawTarget& target, fui::Rect body, const Model& model);
void draw(fui::DrawTarget& target, const Model& model, const Layout& layout);

template <typename Frame>
void build(Frame& frame, const Model& model, const Layout& g) {
  draw(frame.target(), model, g);
  const auto hit = [&frame](const fui::Rect r, const int value) {
    if (!r.empty()) frame.hit(r, kSelect, static_cast<int16_t>(value), fui::InputTouch);
  };
  if (model.style == Style::Bookshelf) {
    for (int n = 0; n < g.shelfCount; ++n) hit(g.shelf[n], n);
    if (model.bookCount > 0) hit(g.strip, 0);
  } else if (model.bookCount > 0) {
    hit(model.style == Style::Framed ? g.card : g.cover, model.focus);
    if (model.style != Style::Framed) {
      hit(g.title, model.focus);
      hit(g.author, model.focus);
    }
    if (model.bookCount > 1) {
      hit(g.previous, kPreviousBook);
      hit(g.next, kNextBook);
      hit(g.sides[0], kPreviousBook);
      hit(g.sides[1], kNextBook);
    }
  }
  for (int n = 0; n < g.dockCount; ++n) hit(g.dock[n], model.bookCount + n);
}

}  // namespace homestyles
