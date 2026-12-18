#pragma once

// FORK CHANGE (CrossRetro): the Bible reader's screens. Freestanding Toybox
// builders: the activity hands over a Model and routes what comes back.
//
//   Library   the Bibles found on the card; tap one to read it at your place.
//   Books     the 66 books as tiles, Old and New Testament on their own pages.
//   Chapters  a book's chapters as numbered tiles.
//   Verses    a chapter's verses as numbered tiles, to start at one.
//   Reader    the chapter, a page at a time, with < and > to turn pages (and
//             chapters at the ends), GO TO for the books and BIBLES to switch
//             translation at the same verse.
//   Notice    a sentence and a way back, for what went wrong.

#include <string>

#include "../ui/ToyboxScreen.h"
#include "../ui/ToyboxWrappedText.h"
#include "BibleCanon.h"

namespace bibleui {

namespace fui = freeink::ui;

constexpr fui::ActionId ActionBack = 1;
constexpr fui::ActionId ActionModule = 2;  // value: the module's place in the list
constexpr fui::ActionId ActionGrid =
    3;  // a tile of the grid: which one is tileAt()'s to say  // value: the book, from 0
constexpr fui::ActionId ActionPagePrev = 6;
constexpr fui::ActionId ActionPageNext = 7;
constexpr fui::ActionId ActionGoTo = 8;
constexpr fui::ActionId ActionBibles = 9;
constexpr fui::ActionId ActionTestament = 10;  // value: 0 Old, 1 New
constexpr fui::ActionId ActionGridPrev = 11;
constexpr fui::ActionId ActionGridNext = 12;
constexpr fui::ActionId ActionNoticeOk = 13;

enum class View : uint8_t { Library, Books, Chapters, Verses, Reader, Notice };

struct LibraryRow {
  const char* name = "";
  const char* description = "";
  // Why it cannot be read, or nullptr.
  const char* problem = nullptr;
  bool current = false;
};

struct Model {
  View view = View::Library;
  bible::Place place;

  // Library.
  const LibraryRow* rows = nullptr;
  int rowCount = 0;
  int libraryPage = 0;
  // Where the Bibles go, for the empty library's instructions.
  const char* folderHint = "/Bible/";

  // The versification of the Bible being read: which books there are, in
  // what order, and their chapters and verses.
  const bible::Canon* canon = &bible::kjv();

  // Books: which shelf of books is showing (a BookTab). Chapters and Verses:
  // which page.
  int testament = 0;
  int gridPage = 0;

  // Reader.
  const char* moduleName = "";
  const char* text = "";
  toybox::WrappedText* wrap = nullptr;
  uint32_t topLine = 0;
  bool canPrev = false;
  bool canNext = false;

  // Notice.
  const char* noticeTitle = "";
  const char* noticeText = "";
};

// The reading rect, the one place both the drawing and the paging measure.
fui::Rect readerBody(const fui::DeviceContext& device);
fui::TextStyle readerStyle();

// The book, chapter or verse grid as drawn: one hit area for all of it (a
// screen has room for 24 hit areas and Psalms has 150 chapters), so the
// activity asks tileAt() which tile a tap landed on.
// The book grid's tabs: the Old Testament, the New, and the books beyond the
// KJV's 66 (the Apocrypha, or the deuterocanonical books) when the Bible has
// any. A tab with no books is not shown.
enum BookTab : int { TabOld = 0, TabNew = 1, TabMore = 2 };
constexpr int kBookTabs = 3;
// The tab a book is on.
int tabOf(int book);
// The books of `tab` in `canon`, in its order, into `out`; returns how many.
int booksOnTab(const bible::Canon& canon, int tab, uint8_t* out);
// The tab to show for `wanted`: itself, or the first with any books.
int shownTab(const bible::Canon& canon, int wanted);

struct Grid {
  fui::Rect area;
  int columns = 1;
  int rows = 1;
  int16_t tileW = 0;
  int16_t tileH = 0;
  int count = 0;  // tiles on this page
  int first = 0;  // the value of the first: a chapter or verse number
  // The books, for the book grid: each tile's value is its book's number.
  bool books = false;
  uint8_t values[bible::kCatalogBooks] = {};
};

// The grid `model` shows: its view, its testament or page.
Grid gridFor(const fui::DeviceContext& device, const Model& model);
fui::Rect tileRect(const Grid& grid, int index);
// The value of the tile at (x, y), or -1 between tiles or past the last.
int tileAt(const Grid& grid, int x, int y);

// How many grid tiles fit a page, and how many pages a grid of `count` needs.
int tilesPerPage(const fui::DeviceContext& device, View view);
int pagesFor(const fui::DeviceContext& device, View view, int count);
// Library rows on one page.
int rowsPerPage(const fui::DeviceContext& device);

// "JOHN 3".
std::string chapterTitle(const bible::Place& place);

void build(toybox::Screen& screen, const Model& model);

}  // namespace bibleui
