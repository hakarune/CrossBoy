// FORK CHANGE (CrossRetro): the Bible reader's screens. See BibleScreens.h.

#include "BibleScreens.h"

#include <cstdio>

#include "../ui/ToyboxBackChrome.h"

namespace bibleui {

namespace {

namespace b = bible;

constexpr int16_t kTileGap = 6;
constexpr int16_t kTabHeight = 52;
// The smallest tile still comfortable for a finger.
constexpr int16_t kMinTile = 56;
// A library row: the module's short name over its description.
constexpr int16_t kLibraryRow = 76;

int16_t footerTop(const fui::DeviceContext& device) {
  return static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight);
}

// The solid black pill, or a spent one when it has no action.
void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action,
          const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  button.styles = action == fui::NO_ACTION ? toybox::disabledButtonStyles() : toybox::invertedStyles();
  screen.button(button, rect);
}

// An outlined tile, filled black when it is the one you are on. A screen of
// sixty-odd solid tiles would be a wall of ink. Drawn rather than registered:
// the grid is one hit area (see Grid).
void drawTile(toybox::Screen& screen, const fui::Rect& rect, const char* label, const bool current) {
  fui::DrawTarget& target = screen.target();
  if (current) {
    target.fill(rect, fui::Paint::solid(fui::Color::Black));
  } else {
    target.stroke(rect, fui::Paint::solid(fui::Color::Black), 2);
  }
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = fui::TextAlign::Center;
  style.color = current ? fui::Color::White : fui::Color::Black;
  const int16_t lh = target.lineHeight(style.font);
  target.text(fui::makeRect(static_cast<int16_t>(rect.x + 2), static_cast<int16_t>(rect.y + (rect.height - lh) / 2),
                            static_cast<int16_t>(rect.width - 4), lh),
              label, style);
}

// A row of equal buttons across the foot of the screen.
void footer(toybox::Screen& screen, const char* const* labels, const fui::ActionId* actions, const int count) {
  const fui::DeviceContext& device = screen.device();
  const int16_t usable = static_cast<int16_t>(device.width - 2 * toybox::kMargin);
  const int16_t width = static_cast<int16_t>((usable - (count - 1) * toybox::kGutter) / count);
  for (int i = 0; i < count; ++i) {
    const int16_t x = static_cast<int16_t>(toybox::kMargin + i * (width + toybox::kGutter));
    const int16_t w = i == count - 1 ? static_cast<int16_t>(toybox::kMargin + usable - x) : width;
    pill(screen, fui::makeRect(x, footerTop(device), w, toybox::kPillHeight), labels[i], actions[i]);
  }
}

// An outlined chip for the testament tabs, black when chosen.
void tab(toybox::Screen& screen, const fui::Rect& rect, const char* label, const int16_t value, const bool current) {
  fui::ButtonProps button;
  button.label = label;
  button.action = ActionTestament;
  button.value = value;
  button.styles = current ? toybox::invertedStyles() : toybox::rowStyles();
  screen.button(button, rect);
}

int columnsFor(const fui::DeviceContext& device, const View view) {
  const bool wide = device.width > device.height;
  if (view == View::Books) return wide ? 8 : 4;
  return wide ? 10 : 5;
}

// The room the grid has: below the chrome (and the testament tabs), above the
// paging footer. The books never page, so they have no footer: Back is the
// way back to the chapter.
fui::Rect gridArea(const fui::DeviceContext& device, const View view) {
  int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  int16_t bottom = static_cast<int16_t>(footerTop(device) - toybox::kGutter);
  if (view == View::Books) {
    top = static_cast<int16_t>(top + kTabHeight + toybox::kGutter);
    bottom = static_cast<int16_t>(device.height - toybox::kMargin);
  }
  return fui::makeRect(static_cast<int16_t>(toybox::kMargin), top,
                       static_cast<int16_t>(device.width - 2 * toybox::kMargin), static_cast<int16_t>(bottom - top));
}

int rowsFor(const fui::DeviceContext& device, const View view) {
  const fui::Rect area = gridArea(device, view);
  int rows = (area.height + kTileGap) / (kMinTile + kTileGap);
  return rows < 1 ? 1 : rows;
}

void drawGrid(toybox::Screen& screen, const Grid& grid, const int currentValue, const char* const* labels) {
  for (int i = 0; i < grid.count; ++i) {
    char number[12];
    std::snprintf(number, sizeof(number), "%d", grid.first + i);
    const int value = grid.books ? grid.values[i] : grid.first + i;
    drawTile(screen, tileRect(grid, i), labels != nullptr ? labels[i] : number, value == currentValue);
  }
  if (grid.count > 0) screen.frame().hit(grid.area, ActionGrid, 0);
}

void pageFooter(toybox::Screen& screen, const int page, const int pages) {
  if (pages <= 1) return;
  const fui::DeviceContext& device = screen.device();
  const int16_t usable = static_cast<int16_t>(device.width - 2 * toybox::kMargin);
  const int16_t third = static_cast<int16_t>((usable - 2 * toybox::kGutter) / 3);
  pill(screen, fui::makeRect(toybox::kMargin, footerTop(device), third, toybox::kPillHeight), "< PREV",
       page > 0 ? ActionGridPrev : fui::NO_ACTION);
  char label[28];
  std::snprintf(label, sizeof(label), "%d / %d", page + 1, pages);
  fui::TextStyle middle;
  middle.font = toybox::kUiFont;
  middle.align = fui::TextAlign::Center;
  const int16_t lh = screen.target().lineHeight(middle.font);
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(toybox::kMargin + third + toybox::kGutter),
                    static_cast<int16_t>(footerTop(device) + (toybox::kPillHeight - lh) / 2), third, lh),
      label, middle);
  pill(screen,
       fui::makeRect(static_cast<int16_t>(toybox::kMargin + 2 * (third + toybox::kGutter)), footerTop(device),
                     static_cast<int16_t>(usable - 2 * (third + toybox::kGutter)), toybox::kPillHeight),
       "NEXT >", page + 1 < pages ? ActionGridNext : fui::NO_ACTION);
}

void buildLibrary(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "BIBLE", ActionBack);
  const fui::DeviceContext& device = screen.device();
  if (model.rowCount == 0) {
    char text[400];
    std::snprintf(text, sizeof(text),
                  "NO BIBLES ON THE CARD YET.\n\nSWORD BIBLE APPS KEEP THEIR BIBLES IN TWO FOLDERS, mods.d AND "
                  "modules. COPY BOTH INTO %s ON THE CARD.\n\n"
                  "EPUB BIBLES OPEN IN THE BOOK READER AS THEY ARE.",
                  model.folderHint);
    fui::TextStyle body;
    body.font = toybox::kBodyFont;
    body.maxLines = 16;
    screen.target().text(screen.body(), text, body);
    return;
  }
  const int perPage = rowsPerPage(device);
  const int pages = (model.rowCount + perPage - 1) / perPage;
  const int page = model.libraryPage < 0 ? 0 : (model.libraryPage >= pages ? pages - 1 : model.libraryPage);
  const int first = page * perPage;
  const int shown = model.rowCount - first < perPage ? model.rowCount - first : perPage;

  fui::ListItem items[16] = {};
  const int count = shown > 16 ? 16 : shown;
  for (int i = 0; i < count; ++i) {
    const LibraryRow& row = model.rows[first + i];
    items[i].label = row.name;
    items[i].subtitle = row.problem != nullptr ? row.problem : row.description;
    items[i].value = row.current ? "OPEN" : nullptr;
    items[i].actionValue = static_cast<int16_t>(first + i);
  }
  fui::ListProps list;
  list.items = items;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = -1;
  list.action = ActionModule;
  list.rowHeight = kLibraryRow;
  // The footer's room is kept whether or not there is a second page, so the
  // rows that fit are the same on every page.
  screen.takeBottom(toybox::kPillHeight, toybox::kGutter);
  screen.list(list, 0, fui::LayoutAnchor::Top);
  pageFooter(screen, page, pages);
}

void buildBooks(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "BOOKS", ActionBack);
  const fui::DeviceContext& device = screen.device();
  const int16_t usable = static_cast<int16_t>(device.width - 2 * toybox::kMargin);
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  const b::Canon& canon = *model.canon;
  uint8_t scratch[b::kCatalogBooks];
  int tabs[kBookTabs];
  int tabCount = 0;
  for (int t = 0; t < kBookTabs; ++t) {
    if (booksOnTab(canon, t, scratch) > 0) tabs[tabCount++] = t;
  }
  const int current = shownTab(canon, model.testament);
  // Two tabs have room for their full names; three share it.
  const char* const longNames[kBookTabs] = {"OLD TESTAMENT", "NEW TESTAMENT", "MORE BOOKS"};
  const char* const shortNames[kBookTabs] = {"OLD", "NEW", "MORE BOOKS"};
  const int16_t width =
      static_cast<int16_t>((usable - (tabCount - 1) * toybox::kGutter) / (tabCount > 0 ? tabCount : 1));
  for (int i = 0; i < tabCount; ++i) {
    const int16_t x = static_cast<int16_t>(toybox::kMargin + i * (width + toybox::kGutter));
    const int16_t w = i == tabCount - 1 ? static_cast<int16_t>(toybox::kMargin + usable - x) : width;
    tab(screen, fui::makeRect(x, top, w, kTabHeight), (tabCount > 2 ? shortNames : longNames)[tabs[i]],
        static_cast<int16_t>(tabs[i]), tabs[i] == current);
  }
  const Grid grid = gridFor(device, model);
  const char* labels[b::kCatalogBooks];
  for (int i = 0; i < grid.count; ++i) labels[i] = b::kBooks[grid.values[i]].label;
  drawGrid(screen, grid, model.place.book, labels);
}

void buildNumbers(toybox::Screen& screen, const Model& model, const View view) {
  const b::Place& place = model.place;
  const b::Canon& canon = *model.canon;
  const int count =
      view == View::Chapters ? b::chaptersIn(canon, place.book) : b::versesIn(canon, place.book, place.chapter);
  if (view == View::Chapters) {
    toybox::backChrome(screen, b::kBooks[place.book].name, ActionBack);
  } else {
    toybox::backChrome(screen, chapterTitle(place).c_str(), ActionBack);
  }
  const fui::DeviceContext& device = screen.device();
  const int pages = pagesFor(device, view, count);
  const int page = model.gridPage < 0 ? 0 : (model.gridPage >= pages ? pages - 1 : model.gridPage);
  drawGrid(screen, gridFor(device, model), view == View::Chapters ? place.chapter : place.verse, nullptr);
  pageFooter(screen, page, pages);
}

void buildReader(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, chapterTitle(model.place).c_str(), ActionBack, model.moduleName);
  const char* labels[] = {"<", "GO TO", "BIBLES", ">"};
  const fui::ActionId actions[] = {model.canPrev ? ActionPagePrev : fui::NO_ACTION, ActionGoTo, ActionBibles,
                                   model.canNext ? ActionPageNext : fui::NO_ACTION};
  footer(screen, labels, actions, 4);
  if (model.wrap == nullptr) return;
  model.wrap->draw(screen.target(), readerBody(screen.device()), model.text, readerStyle(), model.topLine);
}

void buildNotice(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, model.noticeTitle, ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "OK", ActionNoticeOk);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.maxLines = 14;
  screen.target().text(screen.body(), model.noticeText, body);
}

}  // namespace

Grid gridFor(const fui::DeviceContext& device, const Model& model) {
  Grid grid;
  const View view = model.view;
  grid.area = gridArea(device, view);
  grid.columns = columnsFor(device, view);
  if (view == View::Books) {
    grid.books = true;
    grid.count = booksOnTab(*model.canon, shownTab(*model.canon, model.testament), grid.values);
    grid.rows = grid.count > 0 ? (grid.count + grid.columns - 1) / grid.columns : 1;
  } else {
    const b::Place& place = model.place;
    const b::Canon& canon = *model.canon;
    const int total =
        view == View::Chapters ? b::chaptersIn(canon, place.book) : b::versesIn(canon, place.book, place.chapter);
    const int per = tilesPerPage(device, view);
    const int pages = pagesFor(device, view, total);
    const int page = model.gridPage < 0 ? 0 : (model.gridPage >= pages ? pages - 1 : model.gridPage);
    grid.rows = rowsFor(device, view);
    grid.first = page * per + 1;
    grid.count = total - page * per < per ? total - page * per : per;
  }
  grid.tileW = static_cast<int16_t>((grid.area.width - (grid.columns - 1) * kTileGap) / grid.columns);
  grid.tileH = static_cast<int16_t>((grid.area.height - (grid.rows - 1) * kTileGap) / grid.rows);
  if (grid.tileH > 72) grid.tileH = 72;
  // The hit area is the tiles, not the room below them.
  const int usedRows = (grid.count + grid.columns - 1) / grid.columns;
  grid.area.height = static_cast<int16_t>(usedRows * grid.tileH + (usedRows > 0 ? usedRows - 1 : 0) * kTileGap);
  return grid;
}

fui::Rect tileRect(const Grid& grid, const int index) {
  const int col = index % grid.columns;
  const int row = index / grid.columns;
  return fui::makeRect(static_cast<int16_t>(grid.area.x + col * (grid.tileW + kTileGap)),
                       static_cast<int16_t>(grid.area.y + row * (grid.tileH + kTileGap)), grid.tileW, grid.tileH);
}

int tileAt(const Grid& grid, const int x, const int y) {
  if (x < grid.area.x || y < grid.area.y) return -1;
  const int col = (x - grid.area.x) / (grid.tileW + kTileGap);
  const int row = (y - grid.area.y) / (grid.tileH + kTileGap);
  if (col >= grid.columns) return -1;
  const int index = row * grid.columns + col;
  if (index >= grid.count) return -1;
  const fui::Rect r = tileRect(grid, index);
  if (x >= r.right() || y >= r.bottom()) return -1;
  return grid.books ? grid.values[index] : grid.first + index;
}

int tabOf(const int book) {
  if (book >= b::kStandardBooks) return TabMore;
  return book < b::kStandardOldTestament ? TabOld : TabNew;
}

int booksOnTab(const b::Canon& canon, const int tab, uint8_t* out) {
  int n = 0;
  for (int i = 0; i < b::bookCount(canon); ++i) {
    const int book = canon.books[i].book;
    if (tabOf(book) == tab) out[n++] = static_cast<uint8_t>(book);
  }
  return n;
}

int shownTab(const b::Canon& canon, const int wanted) {
  uint8_t scratch[b::kCatalogBooks];
  if (wanted >= 0 && wanted < kBookTabs && booksOnTab(canon, wanted, scratch) > 0) return wanted;
  for (int t = 0; t < kBookTabs; ++t) {
    if (booksOnTab(canon, t, scratch) > 0) return t;
  }
  return TabOld;
}

fui::Rect readerBody(const fui::DeviceContext& device) {
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  return fui::makeRect(static_cast<int16_t>(toybox::kMargin), top,
                       static_cast<int16_t>(device.width - 2 * toybox::kMargin),
                       static_cast<int16_t>(footerTop(device) - toybox::kGutter - top));
}

fui::TextStyle readerStyle() {
  fui::TextStyle style;
  style.font = toybox::kBodyFont;
  style.align = fui::TextAlign::Left;
  return style;
}

int tilesPerPage(const fui::DeviceContext& device, const View view) {
  return columnsFor(device, view) * rowsFor(device, view);
}

int pagesFor(const fui::DeviceContext& device, const View view, const int count) {
  const int per = tilesPerPage(device, view);
  return count <= 0 ? 1 : (count + per - 1) / per;
}

int rowsPerPage(const fui::DeviceContext& device) {
  const int16_t room = static_cast<int16_t>(footerTop(device) - toybox::kGutter - toybox::kBodyTop);
  // A row's pitch is its height and the list's 4px gap, plus slack for a
  // description that grows the row.
  int rows = room / (kLibraryRow + 12);
  if (rows > 16) rows = 16;
  return rows < 1 ? 1 : rows;
}

std::string chapterTitle(const bible::Place& place) {
  if (place.book >= bible::kCatalogBooks) return "BIBLE";
  return std::string(bible::kBooks[place.book].name) + " " + std::to_string(place.chapter);
}

void build(toybox::Screen& screen, const Model& model) {
  switch (model.view) {
    case View::Library:
      buildLibrary(screen, model);
      return;
    case View::Books:
      buildBooks(screen, model);
      return;
    case View::Chapters:
    case View::Verses:
      buildNumbers(screen, model, model.view);
      return;
    case View::Reader:
      buildReader(screen, model);
      return;
    case View::Notice:
      buildNotice(screen, model);
      return;
  }
}

}  // namespace bibleui
