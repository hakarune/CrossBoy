// MAHJONG SOLITAIRE's screens (and, below it, MAHJONG's). Included by
// test_ui.cpp just above main(), after crossnexttest, so it uses that file's
// Rendered, CHECK, device()/landscapeDevice() and crossnexttest's chevron and
// panel helpers. Kept in its own file so the suite's main file gains two lines.

#include "../../src/apps_local/mahjong/MahjongScreens.h"
#include "../../src/apps_local/mahjong/MahjongSolitaireScreens.h"

namespace mahjongtest {

using crossnexttest::chevronRoutes;
using crossnexttest::insidePanel;

void solBuild(Rendered& out, const fui::DeviceContext& ctx, const mjsolui::Model& model) {
  crossnexttest::buildOn<mjsolui::Model, mjsolui::build>(out, ctx, model);
}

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

void solitaireEveryScreenHasItsChevron() {
  mjsol::Board board;
  mjsol::deal(board, 0, 11);
  const fui::DeviceContext devices[] = {device(), landscapeDevice()};
  const mjsolui::View views[] = {mjsolui::View::Menu, mjsolui::View::Board, mjsolui::View::HowTo,
                                 mjsolui::View::Result};
  for (const auto& ctx : devices) {
    for (const auto view : views) {
      Rendered out;
      mjsolui::Model model;
      model.board = &board;
      model.view = view;
      solBuild(out, ctx, model);
      CHECK(chevronRoutes(out, mjsolui::ActionBack));
      CHECK(!out.interactions.overflowed());
    }
  }
}

// Every layout fits the panel in both orientations with its stack's edge, the
// tiles are big enough to read, and a tap anywhere on a tile's face finds that
// tile or one stacked on top of it.
void solitaireBoardsFitAndTapsFindTheTopTile() {
  const fui::DeviceContext devices[] = {device(), landscapeDevice()};
  for (const auto& ctx : devices) {
    for (int li = 0; li < mjsol::layoutCount(); ++li) {
      mjsol::Board board;
      mjsol::deal(board, li, 3);
      const mjsolui::Geometry g = mjsolui::geometry(ctx, li);
      CHECK(insidePanel(g.area, ctx));
      CHECK(g.tileW >= 40);
      CHECK(g.tileH > g.tileW);
      const mjsol::Layout& l = mjsol::layout(li);
      for (int i = 0; i < l.count; ++i) {
        const fui::Rect r = mjsolui::tileRect(g, l.spots[i]);
        const fui::Rect withEdge =
            fui::makeRect(r.x, r.y, static_cast<int16_t>(r.width + g.depth), static_cast<int16_t>(r.height + g.depth));
        CHECK(withEdge.x >= g.area.x && withEdge.y >= g.area.y && withEdge.right() <= g.area.right() &&
              withEdge.bottom() <= g.area.bottom());
        const int found = mjsolui::tileAt(ctx, board, r.x + r.width / 2, r.y + r.height / 2);
        CHECK(found != mjsol::kNone);
        if (found != mjsol::kNone) CHECK(found == i || l.spots[found].z > l.spots[i].z);
      }
      // Outside every tile, nothing.
      CHECK(mjsolui::tileAt(ctx, board, g.area.x, g.area.bottom() - 1) == mjsol::kNone ||
            mjsol::layout(li).spots[0].x == 0);
    }
  }
}

void solitaireButtonsRouteAndTheBoardIsOneTarget() {
  mjsol::Board board;
  mjsol::deal(board, 1, 9);
  const fui::DeviceContext devices[] = {device(), landscapeDevice()};
  for (const auto& ctx : devices) {
    Rendered out;
    mjsolui::Model model;
    model.board = &board;
    model.view = mjsolui::View::Board;
    solBuild(out, ctx, model);
    const fui::ActionId actions[] = {mjsolui::ActionUndo, mjsolui::ActionHint, mjsolui::ActionShuffle};
    for (const auto action : actions) {
      int x = 0;
      int y = 0;
      CHECK(centreOf(out, action, x, y));
      CHECK(out.tap(x, y).action == action);
    }
    // The board takes the tap wherever a tile stands.
    const mjsolui::Geometry g = mjsolui::geometry(ctx, 1);
    const fui::Rect first = mjsolui::tileRect(g, mjsol::layout(1).spots[0]);
    CHECK(out.tap(first.x + first.width / 2, first.y + first.height / 2).action == mjsolui::ActionBoard);
    CHECK(drewLabelWhole(out, "UNDO") && drewLabelWhole(out, "HINT") && drewLabelWhole(out, "SHUFFLE"));
  }
}

void solitaireMenuRowsGoWhereTheySay() {
  mjsol::Board board;
  Rendered out;
  mjsolui::Model model;
  model.board = &board;
  solBuild(out, device(), model);
  int rows = 0;
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    const auto& hit = out.interactions.data()[i];
    if (hit.action != mjsolui::ActionMenuRow) continue;
    CHECK(out.tap(hit.rect.x + hit.rect.width / 2, hit.rect.y + hit.rect.height / 2).value == hit.value);
    ++rows;
  }
  CHECK(rows == static_cast<int>(mjsolui::MenuRow::Count));
  CHECK(drewLabelWhole(out, "PLAY"));
  CHECK(drewLabelWhole(out, "PYRAMID"));
}

// --- MAHJONG ----------------------------------------------------------------

void mjBuild(Rendered& out, const fui::DeviceContext& ctx, const mj4ui::Model& model) {
  crossnexttest::buildOn<mj4ui::Model, mj4ui::build>(out, ctx, model);
}

// A game stepped until the player has a move: their turn to discard, or a
// claim to answer, or the hand over.
mj4::Game gameAt(const uint32_t seed, const mj4::Phase want) {
  mj4::Game g;
  mj4::newMatch(g, seed);
  for (int guard = 0; guard < 3000 && g.phase != mj4::Phase::Over; ++guard) {
    if (g.phase == want && (want != mj4::Phase::Act || g.turn == 0)) return g;
    if (mj4::step(g)) continue;
    if (g.phase == mj4::Phase::PlayerClaim) {
      mj4::playerClaim(g, mj4::Claim::Pass);
    } else if (g.phase == mj4::Phase::Act && g.turn == 0) {
      mj4::playerDiscard(g, mj4::suggestDiscard(g, 0));
    }
  }
  return g;
}

bool overlaps(const fui::Rect& a, const fui::Rect& b) {
  return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

void mahjongEveryScreenHasItsChevron() {
  const fui::DeviceContext devices[] = {device(), landscapeDevice()};
  const mj4::Phase phases[] = {mj4::Phase::Act, mj4::Phase::PlayerClaim, mj4::Phase::Over};
  for (const auto& ctx : devices) {
    for (const auto phase : phases) {
      const mj4::Game g = gameAt(7, phase);
      const mj4ui::View views[] = {mj4ui::View::Menu, mj4ui::View::Table, mj4ui::View::HowTo};
      for (const auto view : views) {
        Rendered out;
        mj4ui::Model model;
        model.game = &g;
        model.view = view;
        model.selected = 0;
        mjBuild(out, ctx, model);
        CHECK(chevronRoutes(out, mj4ui::ActionBack));
        CHECK(!out.interactions.overflowed());
      }
    }
  }
}

// The table's parts fit the panel without covering one another, the hand's
// tiles are big enough to read, and every slot is inside the hand's target.
void mahjongTableFits() {
  const fui::DeviceContext devices[] = {device(), landscapeDevice()};
  for (const auto& ctx : devices) {
    const mj4ui::TableGeometry g = mj4ui::tableGeometry(ctx);
    const fui::Rect parts[] = {g.opponent[0], g.opponent[1], g.opponent[2], g.river[0], g.river[1], g.river[2],
                               g.river[3],    g.you,         g.status,      g.hand,     g.buttons};
    const int n = static_cast<int>(sizeof(parts) / sizeof(parts[0]));
    for (int i = 0; i < n; ++i) {
      CHECK(insidePanel(parts[i], ctx));
      CHECK(parts[i].y >= toybox::kBodyTop);
      for (int j = i + 1; j < n; ++j) CHECK(!overlaps(parts[i], parts[j]));
    }
    CHECK(g.tileW >= 40);
    CHECK(g.smallW >= 18);
    for (int count = 13; count <= 14; ++count) {
      for (int slot = 0; slot < count; ++slot) {
        const fui::Rect r = mj4ui::slotRect(g, slot, count, count == 14);
        CHECK(r.x >= g.hand.x && r.y >= g.hand.y && r.right() <= g.hand.right() && r.bottom() <= g.hand.bottom());
        CHECK(mj4ui::slotAt(g, count, count == 14, r.x + r.width / 2, r.y + r.height / 2) == slot);
      }
    }
  }
}

void mahjongButtonsRoute() {
  const fui::DeviceContext devices[] = {device(), landscapeDevice()};
  for (const auto& ctx : devices) {
    // The player's turn with a tile picked: the hand and DISCARD route.
    mj4::Game g = gameAt(21, mj4::Phase::Act);
    CHECK(g.phase == mj4::Phase::Act && g.turn == 0);
    Rendered out;
    mj4ui::Model model;
    model.game = &g;
    model.view = mj4ui::View::Table;
    model.selected = 2;
    mjBuild(out, ctx, model);
    int x = 0;
    int y = 0;
    CHECK(centreOf(out, mj4ui::ActionDiscard, x, y));
    CHECK(out.tap(x, y).action == mj4ui::ActionDiscard);
    const fui::Rect slot = mj4ui::slotRect(mj4ui::tableGeometry(ctx), 4, 14, true);
    CHECK(out.tap(slot.x + slot.width / 2, slot.y + slot.height / 2).action == mj4ui::ActionHand);
    CHECK(drewLabelWhole(out, "DISCARD"));

    // A claim on the table: PASS and each offered claim route.
    for (uint32_t seed = 1; seed < 200; ++seed) {
      mj4::Game c = gameAt(seed, mj4::Phase::PlayerClaim);
      if (c.phase != mj4::Phase::PlayerClaim) continue;
      Rendered claim;
      model.game = &c;
      model.selected = -1;
      mjBuild(claim, ctx, model);
      CHECK(centreOf(claim, mj4ui::ActionPass, x, y));
      CHECK(claim.tap(x, y).action == mj4ui::ActionPass);
      const mj4::Options o = mj4::claimOptions(c);
      if (o.pung) CHECK(centreOf(claim, mj4ui::ActionPung, x, y) && claim.tap(x, y).action == mj4ui::ActionPung);
      if (o.chowCount) CHECK(centreOf(claim, mj4ui::ActionChow, x, y) && claim.tap(x, y).action == mj4ui::ActionChow);
      CHECK(!claim.interactions.overflowed());
      break;
    }

    // The hand over: NEXT HAND and MENU.
    mj4::Game over = gameAt(5, mj4::Phase::Over);
    CHECK(over.phase == mj4::Phase::Over);
    Rendered end;
    model.game = &over;
    mjBuild(end, ctx, model);
    CHECK(centreOf(end, mj4ui::ActionNextHand, x, y) && end.tap(x, y).action == mj4ui::ActionNextHand);
    CHECK(centreOf(end, mj4ui::ActionDone, x, y) && end.tap(x, y).action == mj4ui::ActionDone);
  }
}

void mahjongMenuRowsGoWhereTheySay() {
  mj4::Game g;
  Rendered out;
  mj4ui::Model model;
  model.game = &g;
  mjBuild(out, device(), model);
  int rows = 0;
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    const auto& hit = out.interactions.data()[i];
    if (hit.action != mj4ui::ActionMenuRow) continue;
    CHECK(out.tap(hit.rect.x + hit.rect.width / 2, hit.rect.y + hit.rect.height / 2).value == hit.value);
    ++rows;
  }
  CHECK(rows == static_cast<int>(mj4ui::MenuRow::Count));
  CHECK(drewLabelWhole(out, "PLAY"));
  CHECK(drewLabelWhole(out, "NORMAL"));
}

void run() {
  mahjongEveryScreenHasItsChevron();
  mahjongTableFits();
  mahjongButtonsRoute();
  mahjongMenuRowsGoWhereTheySay();
  solitaireEveryScreenHasItsChevron();
  solitaireBoardsFitAndTapsFindTheTopTile();
  solitaireButtonsRouteAndTheBoardIsOneTarget();
  solitaireMenuRowsGoWhereTheySay();
}

}  // namespace mahjongtest
