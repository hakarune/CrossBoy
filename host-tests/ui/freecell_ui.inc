// FREECELL's screens. Included by test_ui.cpp just above main(), after
// crossnexttest and mahjongtest, so it uses that file's Rendered, CHECK,
// device() and crossnexttest's chevron and panel helpers. It carries its own
// centreOf: clang-format sorts the includes alphabetically, which puts this
// file ahead of mahjong_ui.inc.

#include "../../src/apps_local/freecell/FreeCellScreens.h"

namespace freecelltest {

using crossnexttest::chevronRoutes;
using crossnexttest::insidePanel;

bool centreOf(const Rendered& out, const fui::ActionId action, int& x, int& y) {
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    const auto& hit = out.interactions.data()[i];
    if (hit.action != action) continue;
    x = hit.rect.x + hit.rect.width / 2;
    y = hit.rect.y + hit.rect.height / 2;
    return true;
  }
  return false;
}

void fcBuild(Rendered& out, const fui::DeviceContext& ctx, const freecellui::Model& model) {
  crossnexttest::buildOn<freecellui::Model, freecellui::build>(out, ctx, model);
}

void everyScreenHasItsChevron() {
  freecell::Board board;
  freecell::deal(board, 1);
  const freecellui::View views[] = {freecellui::View::Menu, freecellui::View::Board, freecellui::View::HowTo,
                                    freecellui::View::Result};
  for (const auto view : views) {
    Rendered out;
    freecellui::Model model;
    model.board = &board;
    model.view = view;
    fcBuild(out, device(), model);
    CHECK(chevronRoutes(out, freecellui::ActionBack));
    CHECK(!out.interactions.overflowed());
  }
}

// The longest column a deal can grow (seven dealt, then a king-down run of
// twelve on it) still fits above UNDO with every card's index readable.
void columnsFitAndTapsFindTheCard() {
  const fui::DeviceContext ctx = device();
  const freecellui::Geometry g = freecellui::geometry(ctx);
  CHECK(insidePanel(g.area, ctx));
  CHECK(insidePanel(g.undo, ctx));
  CHECK(g.cardW >= 50);
  for (int h = 1; h <= 19; ++h) {
    const fui::Rect last = freecellui::cardRect(g, 7, h - 1, h);
    CHECK(last.right() <= ctx.width - 4);
    CHECK(last.bottom() <= g.cascadeBottom);
    CHECK(freecellui::fanStep(g, h) >= 24);
  }
  freecell::Board board;
  freecell::deal(board, 1);
  for (int c = 0; c < freecell::kCascades; ++c) {
    const int h = board.heights[c];
    for (int i = 0; i < h; ++i) {
      const fui::Rect r = freecellui::cardRect(g, c, i, h);
      const freecellui::Hit hit = freecellui::placeAt(g, board, r.x + r.width / 2, r.y + 6);
      CHECK(hit.place == c && hit.index == i);
    }
  }
  for (int p = freecell::kFirstCell; p < freecell::kPlaces; ++p) {
    const fui::Rect r = freecellui::cardRect(g, p, 0, 0);
    CHECK(freecellui::placeAt(g, board, r.x + r.width / 2, r.y + r.height / 2).place == p);
  }
}

// A ten's rank must not run into its corner suit: the narrowest index.
void ranksClearTheirSuits() {
  freecell::Board board;
  freecell::deal(board, 1);
  Rendered out;
  freecellui::Model model;
  model.board = &board;
  model.view = freecellui::View::Board;
  fcBuild(out, device(), model);
  const freecellui::Geometry g = freecellui::geometry(device());
  int tens = 0;
  for (const auto& run : out.target.texts) {
    if (run.text != "10" || run.rect.y < g.topY) continue;
    ++tens;
    CHECK(run.rect.x + run.width <= run.rect.x - 5 + g.cardW - 5 - 18);
  }
  CHECK(tens == 4);
}

void boardAndUndoRoute() {
  freecell::Board board;
  freecell::deal(board, 3);
  Rendered out;
  freecellui::Model model;
  model.board = &board;
  model.view = freecellui::View::Board;
  model.selectedPlace = 2;
  model.selectedCount = 1;
  fcBuild(out, device(), model);
  int x = 0;
  int y = 0;
  CHECK(centreOf(out, freecellui::ActionUndo, x, y));
  CHECK(out.tap(x, y).action == freecellui::ActionUndo);
  const freecellui::Geometry g = freecellui::geometry(device());
  const fui::Rect cell = freecellui::cardRect(g, freecell::kFirstCell, 0, 0);
  CHECK(out.tap(cell.x + 10, cell.y + 10).action == freecellui::ActionBoard);
  const fui::Rect deep = freecellui::cardRect(g, 5, 0, board.heights[5]);
  CHECK(out.tap(deep.x + 10, deep.y + 10).action == freecellui::ActionBoard);
  CHECK(drewLabelWhole(out, "UNDO"));
}

void menuRowsGoWhereTheySay() {
  freecell::Board board;
  Rendered out;
  freecellui::Model model;
  model.board = &board;
  fcBuild(out, device(), model);
  int rows = 0;
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    const auto& hit = out.interactions.data()[i];
    if (hit.action != freecellui::ActionMenuRow) continue;
    CHECK(out.tap(hit.rect.x + hit.rect.width / 2, hit.rect.y + hit.rect.height / 2).value == hit.value);
    ++rows;
  }
  CHECK(rows == static_cast<int>(freecellui::MenuRow::Count));
  CHECK(drewLabelWhole(out, "PLAY"));
  CHECK(drewLabelWhole(out, "NEW DEAL"));
}

void run() {
  everyScreenHasItsChevron();
  columnsFitAndTapsFindTheCard();
  ranksClearTheirSuits();
  boardAndUndoRoute();
  menuRowsGoWhereTheySay();
}

}  // namespace freecelltest
