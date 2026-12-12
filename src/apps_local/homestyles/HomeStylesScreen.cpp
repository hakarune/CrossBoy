#include "HomeStylesScreen.h"

#include <algorithm>
#include <cstdio>

namespace homestyles {
namespace {

constexpr int kBorder = 2;
constexpr int kIcon = 32;
constexpr int kArrow = 44;

fui::Paint ink(const bool on = true) { return fui::Paint::solid(on ? fui::Color::Black : fui::Color::White); }

void label(fui::DrawTarget& t, const fui::Rect r, const char* s, const fui::FontId font, const int lines = 1,
           const fui::TextAlign align = fui::TextAlign::Left, const bool bold = false, const bool white = false) {
  if (s == nullptr || *s == 0 || r.width <= 0 || r.height <= 0) return;
  fui::TextStyle st;
  st.font = font;
  st.align = align;
  st.bold = bold;
  st.color = white ? fui::Color::White : fui::Color::Black;
  const int lh = std::max<int>(1, t.lineHeight(font));
  st.maxLines = static_cast<uint8_t>(std::clamp(std::min(lines, r.height / lh), 1, 8));
  t.text(r, s, st);
}

void percent(char* out, const size_t size, const int value) {
  std::snprintf(out, size, "%d%%", std::clamp(value, 0, 100));
}

// Lays `count` dock cells into `area`, `columns` to a row, each row centered.
void dockGrid(Layout& g, const fui::Rect area, const int count, const int columns, const int cellHeight) {
  g.dockCount = std::min(count, kMaxDock);
  const int cols = std::max(1, columns);
  const int cellWidth = area.width / cols;
  for (int n = 0; n < g.dockCount; ++n) {
    const int row = n / cols;
    const int inRow = std::min(cols, g.dockCount - row * cols);
    const int left = area.x + (area.width - inRow * cellWidth) / 2;
    g.dock[n] = fui::makeRect(left + (n % cols) * cellWidth, area.y + row * cellHeight, cellWidth, cellHeight);
  }
}

// The hero cover, centered in `art`, with a side cover peeking out each side.
void heroCover(Layout& g, const fui::Rect art) {
  const int width = std::max(1, std::min(art.width * 62 / 100, art.height * 2 / 3));
  const int height = std::min<int>(art.height, width * 3 / 2);
  g.cover = fui::makeRect(art.x + (art.width - width) / 2, art.y + (art.height - height) / 2, width, height);
  g.coverHeight = height;
  const int side = std::min(width * 40 / 100, (art.width - width) / 2 - 8);
  if (side < 16) return;
  const int sideY = g.cover.y + height / 16;
  g.sides[0] = fui::makeRect(g.cover.x - 8 - side, sideY, side, height * 7 / 8);
  g.sides[1] = fui::makeRect(g.cover.right() + 8, sideY, side, height * 7 / 8);
}

void arrows(Layout& g, const fui::Rect row) {
  g.badge = fui::makeRect(row.x, row.y, std::max(0, row.width - 2 * kArrow - 12), kArrow);
  g.previous = fui::makeRect(row.right() - 2 * kArrow - 4, row.y, kArrow, kArrow);
  g.next = fui::makeRect(row.right() - kArrow, row.y, kArrow, kArrow);
}

}  // namespace

int focusFor(const int selected, const int bookCount, const int last) {
  if (bookCount <= 0) return 0;
  if (selected >= 0 && selected < bookCount) return selected;
  return std::clamp(last, 0, bookCount - 1);
}

int stepBook(const int focus, const int bookCount, const int direction) {
  if (bookCount <= 0) return 0;
  return ((focus + direction) % bookCount + bookCount) % bookCount;
}

Layout layout(const fui::DrawTarget& target, const fui::Rect body, const Model& m) {
  Layout g;
  const int line = target.lineHeight(m.bodyFont);
  const int small = target.lineHeight(m.smallFont);
  const int title = target.lineHeight(m.titleFont);
  const int count = std::min(m.dockCount, kMaxDock);

  switch (m.style) {
    case Style::Carousel: {
      const int dockHeight = kIcon + 18 + small;
      dockGrid(g, fui::makeRect(body.x, body.bottom() - dockHeight, body.width, dockHeight), count, count, dockHeight);
      g.card = fui::makeRect(body.x, body.y, body.width, body.height - dockHeight - 8);
      const fui::Rect inner = g.card.inset(fui::Insets{8, 8, 8, 8});
      arrows(g, inner);
      const int top = kArrow + 12;
      const int footer = 18 + 2 * title + small + 36;
      heroCover(g, fui::makeRect(inner.x, inner.y + top, inner.width, std::max(64, inner.height - top - footer)));
      g.dots = fui::makeRect(inner.x, g.cover.bottom() + 8, inner.width, 8);
      g.title = fui::makeRect(inner.x, g.dots.bottom() + 8, inner.width, 2 * title);
      g.author = fui::makeRect(inner.x, g.title.bottom(), inner.width, small + 4);
      g.progress = fui::makeRect(inner.x + 16, g.author.bottom() + 6, inner.width - 32, std::max(small, 16));
      break;
    }
    case Style::Carousel2: {
      const int cellHeight = kIcon + 18 + small;
      const int rows = (count + 2) / 3;
      const fui::Rect dock = fui::makeRect(body.x, body.bottom() - rows * cellHeight, body.width, rows * cellHeight);
      dockGrid(g, dock, count, 3, cellHeight);
      g.card = fui::makeRect(body.x, body.y, body.width, dock.y - 12 - body.y);
      const int footer = 18 + 2 * line + small + 12;
      heroCover(g, fui::makeRect(g.card.x, g.card.y, g.card.width, std::max(64, g.card.height - footer)));
      g.dots = fui::makeRect(g.card.x, g.cover.bottom() + 8, g.card.width, 8);
      g.title = fui::makeRect(g.card.x, g.dots.bottom() + 8, g.card.width, line);
      g.author = fui::makeRect(g.card.x, g.title.bottom(), g.card.width, small + 2);
      g.progress = fui::makeRect(g.card.x, g.author.bottom() + 2, g.card.width, line);
      break;
    }
    case Style::Framed: {
      const int rows = std::max(1, count);
      const int cardHeight = std::max(120, std::min(260, body.height - 12 - rows * 48));
      const int rowHeight = std::min(64, (body.height - cardHeight - 12) / rows);
      g.card = fui::makeRect(body.x, body.y, body.width, cardHeight);
      dockGrid(g, fui::makeRect(body.x, g.card.bottom() + 12, body.width, rowHeight * rows), count, 1, rowHeight);
      const fui::Rect inner = g.card.inset(fui::Insets{10, 10, 10, 10});
      const int coverWidth = std::max(1, std::min(inner.width * 35 / 100, inner.height * 2 / 3));
      g.cover = fui::makeRect(inner.x, inner.y, coverWidth, std::min<int>(inner.height, coverWidth * 3 / 2));
      g.coverHeight = g.cover.height;
      const int x = g.cover.right() + 14;
      arrows(g, fui::makeRect(x, inner.y, inner.right() - x, kArrow));
      g.author = fui::makeRect(x, inner.bottom() - small - 4, inner.right() - x, small + 4);
      g.title = fui::makeRect(x, g.badge.bottom() + 12, inner.right() - x, g.author.y - g.badge.bottom() - 16);
      g.progress = fui::makeRect(g.cover.right() - 60, g.cover.y + 4, 56, small + 6);
      break;
    }
    case Style::Bookshelf: {
      g.heading = fui::makeRect(body.x + 4, body.y, body.width - 8, line + 8);
      const int dockHeight = kIcon + 16;
      dockGrid(g, fui::makeRect(body.x, body.bottom() - dockHeight, body.width, dockHeight), count, count, dockHeight);
      const int stripHeight = line + small + 22;
      g.strip = fui::makeRect(body.x, body.bottom() - dockHeight - 8 - stripHeight, body.width, stripHeight);
      const int gridTop = g.heading.bottom() + 4;
      const int rowHeight = (g.strip.y - 8 - gridTop - 8) / kShelfRows;
      const int columnWidth = body.width / kShelfColumns;
      const int coverHeight = std::max(1, std::min(rowHeight - small - 8, (columnWidth - 12) * 3 / 2));
      const int coverWidth = coverHeight * 2 / 3;
      g.coverHeight = coverHeight;
      g.shelfCount = std::min(m.bookCount, kShelfBooks);
      for (int n = 0; n < g.shelfCount; ++n) {
        const int col = n % kShelfColumns;
        const int row = n / kShelfColumns;
        g.shelf[n] = fui::makeRect(body.x + col * columnWidth + (columnWidth - coverWidth) / 2,
                                   gridTop + row * (rowHeight + 8), coverWidth, coverHeight);
      }
      break;
    }
  }
  if (m.bookCount <= 0) {
    g.previous = g.next = g.sides[0] = g.sides[1] = fui::Rect{};
    g.shelfCount = 0;
  }
  return g;
}

namespace {

void drawDock(fui::DrawTarget& t, const Model& m, const Layout& g) {
  for (int n = 0; n < g.dockCount; ++n) {
    const fui::Rect cell = g.dock[n];
    const DockItem& item = m.dock[n];
    const bool selected = m.selected == m.bookCount + n;
    if (m.style == Style::Framed) {
      if (selected) t.fill(cell, ink());
      if (n > 0) t.fill(fui::makeRect(cell.x, cell.y, cell.width, kBorder), ink());
      if (m.icon) m.icon(t, fui::makeRect(cell.x + 16, cell.y + (cell.height - kIcon) / 2, kIcon, kIcon), item.icon,
                         selected, m.user);
      label(t, fui::makeRect(cell.x + 16 + kIcon + 16, cell.y, cell.width - kIcon - 48, cell.height), item.label,
            m.bodyFont, 1, fui::TextAlign::Left, false, selected);
      continue;
    }
    const bool iconsOnly = m.style == Style::Bookshelf;
    const int artY = iconsOnly ? cell.y + (cell.height - kIcon) / 2 : cell.y + 8;
    const fui::Rect art = fui::makeRect(cell.x + (cell.width - kIcon) / 2, artY, kIcon, kIcon);
    if (selected) t.fill(art.inset(fui::Insets{-5, -5, -5, -5}), ink(), 6);
    if (m.icon) m.icon(t, art, item.icon, selected, m.user);
    if (!iconsOnly) {
      label(t, fui::makeRect(cell.x + 1, art.bottom() + 8, cell.width - 2, cell.bottom() - art.bottom() - 8),
            item.brief, m.smallFont, 1, fui::TextAlign::Center);
    }
  }
  if (m.style == Style::Framed && g.dockCount > 0) {
    const fui::Rect first = g.dock[0];
    const fui::Rect last = g.dock[g.dockCount - 1];
    t.stroke(fui::makeRect(first.x, first.y, first.width, last.bottom() - first.y), ink(), kBorder);
  }
}

void drawArrows(fui::DrawTarget& t, const Model& m, const Layout& g) {
  if (g.badge.empty()) return;
  t.fill(g.badge, ink());
  label(t, g.badge.inset(fui::Insets{0, 8, 0, 8}), m.continueLabel, m.smallFont, 1, fui::TextAlign::Left, true, true);
  const auto paint = m.bookCount > 1 ? ink() : fui::Paint::dither(fui::Color::LightGray);
  for (int n = 0; n < 2; ++n) {
    const fui::Rect box = n ? g.next : g.previous;
    t.stroke(box, paint, kBorder);
    const int cx = box.x + box.width / 2, cy = box.y + box.height / 2, d = n ? 1 : -1;
    t.line({static_cast<int16_t>(cx - d * 5), static_cast<int16_t>(cy - 10)},
           {static_cast<int16_t>(cx + d * 5), static_cast<int16_t>(cy)}, kBorder, paint);
    t.line({static_cast<int16_t>(cx + d * 5), static_cast<int16_t>(cy)},
           {static_cast<int16_t>(cx - d * 5), static_cast<int16_t>(cy + 10)}, kBorder, paint);
  }
}

void ring(fui::DrawTarget& t, const fui::Rect r) { t.stroke(r.inset(fui::Insets{-5, -5, -5, -5}), ink(), 3); }

void drawCarousel(fui::DrawTarget& t, const Model& m, const Layout& g) {
  if (m.style == Style::Carousel) drawArrows(t, m, g);
  const int focus = std::clamp(m.focus, 0, m.bookCount - 1);
  const Book& book = m.books[focus];
  if (m.cover) {
    if (m.bookCount > 1) {
      if (!g.sides[0].empty()) m.cover(t, g.sides[0], stepBook(focus, m.bookCount, -1), m.user);
      if (!g.sides[1].empty()) m.cover(t, g.sides[1], stepBook(focus, m.bookCount, +1), m.user);
    }
    m.cover(t, g.cover, focus, m.user);
  }
  if (m.selected == focus) ring(t, g.cover);
  const int dots = std::min(10, m.bookCount);
  if (dots > 1) {
    const int left = g.dots.x + (g.dots.width - dots * 14) / 2;
    for (int n = 0; n < dots; ++n) {
      const fui::Rect dot = fui::makeRect(left + n * 14, g.dots.y, 8, 8);
      if (n == focus) {
        t.fill(dot, ink());
      } else {
        t.stroke(dot, ink(), 1);
      }
    }
  }
  const bool carousel = m.style == Style::Carousel;
  label(t, g.title, book.title, carousel ? m.titleFont : m.bodyFont, carousel ? 2 : 1, fui::TextAlign::Center,
        !carousel);
  label(t, g.author, book.author, m.smallFont, 1, fui::TextAlign::Center);
  char value[8];
  percent(value, sizeof(value), book.progress);
  if (!carousel) {
    label(t, g.progress, value, m.bodyFont, 1, fui::TextAlign::Center, true);
    t.fill(fui::makeRect(g.card.x, g.card.bottom() + 4, g.card.width, kBorder), ink());
    return;
  }
  fui::TextStyle st;
  st.font = m.smallFont;
  const int valueWidth = t.measureText(m.smallFont, value, st).width;
  const fui::Rect bar = fui::makeRect(g.progress.x, g.progress.y + (g.progress.height - 14) / 2,
                                      std::max(8, g.progress.width - valueWidth - 8), 14);
  t.stroke(bar, ink(), kBorder);
  t.fill(fui::makeRect(bar.x + 2, bar.y + 2, (bar.width - 4) * std::clamp(book.progress, 0, 100) / 100, bar.height - 4),
         ink());
  label(t, fui::makeRect(bar.right() + 8, g.progress.y, valueWidth, g.progress.height), value, m.smallFont);
}

void drawFramed(fui::DrawTarget& t, const Model& m, const Layout& g) {
  t.stroke(g.card, ink(), kBorder);
  drawArrows(t, m, g);
  const int focus = std::clamp(m.focus, 0, m.bookCount - 1);
  const Book& book = m.books[focus];
  if (m.cover) m.cover(t, g.cover, focus, m.user);
  if (book.progress >= 0) {
    char value[8];
    percent(value, sizeof(value), book.progress);
    t.fill(g.progress, ink(false));
    t.stroke(g.progress, ink(), 1);
    label(t, g.progress, value, m.smallFont, 1, fui::TextAlign::Center);
  }
  label(t, g.title, book.title, m.bodyFont, 3);
  label(t, g.author, book.author, m.smallFont);
  if (m.selected == focus) t.stroke(g.card.inset(fui::Insets{4, 4, 4, 4}), ink(), kBorder);
}

void drawShelf(fui::DrawTarget& t, const Model& m, const Layout& g) {
  label(t, g.heading, m.shelfTitle, m.bodyFont, 1, fui::TextAlign::Left, true);
  char value[8];
  for (int n = 0; n < g.shelfCount; ++n) {
    const fui::Rect cover = g.shelf[n];
    const Book& book = m.books[n];
    if (m.cover) m.cover(t, cover, n, m.user);
    if (book.progress >= 0) {
      percent(value, sizeof(value), book.progress);
      fui::TextStyle st;
      st.font = m.smallFont;
      const int w = t.measureText(m.smallFont, value, st).width + 8;
      const fui::Rect badge = fui::makeRect(cover.right() - w - 2, cover.y + 2, w, t.lineHeight(m.smallFont) + 2);
      t.fill(badge, ink());
      label(t, badge, value, m.smallFont, 1, fui::TextAlign::Center, false, true);
    }
    label(t, fui::makeRect(cover.x - 4, cover.bottom() + 4, cover.width + 8, t.lineHeight(m.smallFont)), book.title,
          m.smallFont, 1, fui::TextAlign::Center);
    if (m.selected == n) ring(t, cover);
  }
  t.fill(fui::makeRect(g.strip.x, g.strip.y, g.strip.width, kBorder), ink());
  const Book& current = m.books[0];
  const fui::Rect inner = g.strip.inset(fui::Insets{8, 8, 4, 8});
  const int line = t.lineHeight(m.bodyFont), small = t.lineHeight(m.smallFont);
  label(t, fui::makeRect(inner.x, inner.y, inner.width, line), current.title, m.bodyFont, 1, fui::TextAlign::Left,
        true);
  label(t, fui::makeRect(inner.x, inner.y + line, inner.width, small), current.author, m.smallFont);
  const int barY = inner.y + line + small + 6;
  t.fill(fui::makeRect(inner.x, barY, inner.width, 4), fui::Paint::dither(fui::Color::LightGray));
  t.fill(fui::makeRect(inner.x, barY, inner.width * std::clamp(current.progress, 0, 100) / 100, 4), ink());
}

void drawEmpty(fui::DrawTarget& t, const Model& m, const Layout& g) {
  fui::Rect area = g.card;
  if (m.style == Style::Bookshelf) {
    label(t, g.heading, m.shelfTitle, m.bodyFont, 1, fui::TextAlign::Left, true);
    area = fui::makeRect(g.heading.x, g.heading.bottom(), g.heading.width, g.strip.y - g.heading.bottom());
  } else if (m.style == Style::Framed) {
    t.stroke(area, ink(), kBorder);
  }
  const fui::Rect inner = area.inset(fui::Insets{20, 20, 20, 20});
  const int half = inner.height / 2;
  label(t, fui::makeRect(inner.x, inner.y, inner.width, half), m.emptyTitle, m.bodyFont, 2, fui::TextAlign::Center,
        true);
  label(t, fui::makeRect(inner.x, inner.y + half, inner.width, half), m.emptyHelp, m.smallFont, 3,
        fui::TextAlign::Center);
}

}  // namespace

void draw(fui::DrawTarget& t, const Model& m, const Layout& g) {
  if (m.bookCount <= 0 || m.books == nullptr) {
    drawEmpty(t, m, g);
  } else if (m.style == Style::Framed) {
    drawFramed(t, m, g);
  } else if (m.style == Style::Bookshelf) {
    drawShelf(t, m, g);
  } else {
    drawCarousel(t, m, g);
  }
  drawDock(t, m, g);
}

}  // namespace homestyles
