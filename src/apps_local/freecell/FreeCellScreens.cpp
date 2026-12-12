#include "FreeCellScreens.h"

#include <cstdio>

#include "../cards/CardArt.h"
#include "../ui/ToyboxBackChrome.h"

namespace freecellui {

namespace {

namespace fc = freecell;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);

constexpr int16_t kSide = 8;
constexpr int16_t kGap = 4;
constexpr int16_t kRadius = 6;
constexpr int16_t kMaxStep = 32;
constexpr int16_t kUndoW = 150;

// Foundations in suit order, so the place for a suit never moves.
int foundationColumn(const int place) { return 4 + (place - fc::kFirstFoundation); }

// A card at this size: rank in the top-left corner, suit in the top-right,
// and on a card nothing covers, the large suit below them. The shared
// CardArt face wants 92px; eight columns in portrait leave 56.
void drawCard(toybox::Screen& screen, const fui::Rect& r, const uint8_t card, const bool whole, const bool picked) {
  auto& target = screen.target();
  target.fill(r, picked ? fui::Paint::dither(fui::Color::LightGray) : fui::Paint::solid(fui::Color::White), kRadius);
  target.stroke(r, kInk, picked ? 4 : 2, kRadius);
  fui::TextStyle rank;
  rank.font = toybox::kUiFont;
  rank.align = fui::TextAlign::Left;
  target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(r.x + 5), static_cast<int16_t>(r.y + 4), 30, 28),
                                 toybox::kUiCut),
              cards::rankLabel(cards::rankOf(card)), rank);
  cardart::drawSuit(screen,
                    fui::makeRect(static_cast<int16_t>(r.right() - 5 - 18), static_cast<int16_t>(r.y + 9), 18, 18),
                    cards::suitOf(card), cards::isRed(card));
  if (whole && r.height >= 80) {
    cardart::drawSuit(screen,
                      fui::makeRect(static_cast<int16_t>(r.x + (r.width - 46) / 2),
                                    static_cast<int16_t>(r.bottom() - 46 - 5), 46, 46),
                      cards::suitOf(card), cards::isRed(card));
  }
}

void drawEmpty(toybox::Screen& screen, const fui::Rect& r, const int suit) {
  cardart::drawCardSlot(screen, r);
  if (suit >= 0) {
    cardart::drawSuit(screen,
                      fui::makeRect(static_cast<int16_t>(r.x + (r.width - 18) / 2),
                                    static_cast<int16_t>(r.y + (r.height - 18) / 2), 18, 18),
                      static_cast<cards::Suit>(suit), true);
  }
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  screen.button(button, rect);
}

void line(toybox::Screen& screen, const fui::Rect& rect, const char* text, const fui::TextAlign align) {
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = align;
  style.maxLines = 2;
  screen.target().text(rect, text, style);
}

void buildBoard(toybox::Screen& screen, const Model& model) {
  const fc::Board& board = *model.board;
  char deal[16];
  std::snprintf(deal, sizeof(deal), "#%lu", static_cast<unsigned long>(board.deal));
  toybox::backChrome(screen, "FREECELL", ActionBack, deal);
  const Geometry g = geometry(screen.device());

  for (int c = 0; c < fc::kCells; ++c) {
    const int place = fc::kFirstCell + c;
    const fui::Rect r = cardRect(g, place, 0, 0);
    const uint8_t card = board.cells[c];
    if (card == cards::kNoCard) {
      drawEmpty(screen, r, -1);
    } else {
      drawCard(screen, r, card, true, model.selectedPlace == place);
    }
  }
  for (int s = 0; s < cards::kSuits; ++s) {
    const int place = fc::kFirstFoundation + s;
    const fui::Rect r = cardRect(g, place, 0, 0);
    if (board.foundations[s] == 0) {
      drawEmpty(screen, r, s);
    } else {
      drawCard(screen, r, fc::topOf(board, place), true, false);
    }
  }
  for (int c = 0; c < fc::kCascades; ++c) {
    const int h = board.heights[c];
    if (h == 0) {
      drawEmpty(screen, cardRect(g, c, 0, 1), -1);
      continue;
    }
    const int pickedFrom = model.selectedPlace == c ? h - model.selectedCount : h;
    for (int i = 0; i < h; ++i) {
      drawCard(screen, cardRect(g, c, i, h), board.columns[c][i], i == h - 1, i >= pickedFrom);
    }
  }

  char status[64];
  const char* text = model.message;
  if (model.saveFailed) {
    text = "COULD NOT SAVE TO THE CARD";
  } else if (text == nullptr) {
    std::snprintf(status, sizeof(status), "%u MOVE%s", static_cast<unsigned>(board.moves), board.moves == 1 ? "" : "S");
    text = status;
  }
  line(screen, g.status, text, fui::TextAlign::Left);
  pill(screen, g.undo, "UNDO", ActionUndo);
  screen.frame().hit(g.area, ActionBoard, 0);
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "FREECELL", ActionBack);
  const fc::Board& board = *model.board;
  const bool resume = fc::inProgress(board);
  char progress[48];
  std::snprintf(progress, sizeof(progress), "DEAL #%lu, %u MOVES", static_cast<unsigned long>(board.deal),
                static_cast<unsigned>(board.moves));
  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : "PLAY";
  rows[0].subtitle = resume ? progress : "A RANDOM DEAL";
  rows[1].label = "NEW DEAL";
  rows[1].subtitle = "NUMBERED AS IN WINDOWS FREECELL";
  rows[2].label = "HOW TO PLAY";
  for (int i = 0; i < static_cast<int>(MenuRow::Count); ++i) rows[i].actionValue = static_cast<int16_t>(i);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = static_cast<int16_t>(content.bottom() - listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  // Four aces fanned above the list as the ornament.
  const int16_t w = 92;
  const int16_t h = 122;
  const int16_t span = w + 3 * 56;
  if (listTop - content.y < h + toybox::kGutter * 2) return;
  const int16_t x0 = static_cast<int16_t>(content.x + (content.width - span) / 2);
  const int16_t y0 = static_cast<int16_t>(content.y + (listTop - content.y - h) / 2);
  for (int s = 0; s < 4; ++s) {
    cardart::drawCardFace(screen, fui::makeRect(static_cast<int16_t>(x0 + s * 56), y0, w, h),
                          cards::makeCard(static_cast<cards::Suit>(s), cards::kAce), s == 3 ? h : 56,
                          s == 3 ? cardart::Fan::None : cardart::Fan::Sideways);
  }
}

void buildHowTo(toybox::Screen& screen) {
  toybox::backChrome(screen, "HOW TO PLAY", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "GOT IT", ActionDone);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 20;
  screen.target().text(screen.body(),
                       "BUILD EACH SUIT UP FROM ACE TO KING ON THE FOUR PLACES AT THE TOP RIGHT.\n\nIN THE "
                       "COLUMNS, A CARD GOES ON ONE A RANK HIGHER OF THE OTHER COLOUR. ANY CARD MAY GO TO AN "
                       "EMPTY FREE CELL (TOP LEFT) OR AN EMPTY COLUMN.\n\nTAP A CARD, THEN TAP WHERE IT GOES. "
                       "TAP A RUN'S FIRST CARD TO MOVE THE RUN: THE FREE CELLS AND EMPTY COLUMNS DECIDE HOW "
                       "LONG A RUN CAN MOVE. TAP A PICKED CARD AGAIN TO SEND IT TO THE BEST PLACE.\n\nCARDS "
                       "NOTHING NEEDS ANY MORE GO UP BY THEMSELVES.",
                       body);
}

void buildResult(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "FREECELL", ActionBack);
  const fui::Rect bottom = screen.takeBottom(toybox::kPillHeight, toybox::kGutter);
  const int16_t half = static_cast<int16_t>((bottom.width - toybox::kGutter) / 2);
  pill(screen, fui::makeRect(bottom.x, bottom.y, half, bottom.height), "NEW DEAL", ActionNewDeal);
  pill(screen, fui::makeRect(static_cast<int16_t>(bottom.x + half + toybox::kGutter), bottom.y, half, bottom.height),
       "MENU", ActionDone);
  const fui::Rect body = screen.body();
  fui::TextStyle title;
  title.font = toybox::kDisplayFont;
  title.align = fui::TextAlign::Center;
  const int16_t mid = static_cast<int16_t>(body.y + body.height / 2);
  screen.target().text(fui::makeRect(body.x, static_cast<int16_t>(mid - 70), body.width, 60), "SOLVED", title);
  char detail[48];
  std::snprintf(detail, sizeof(detail), "DEAL #%lu IN %u MOVES", static_cast<unsigned long>(model.board->deal),
                static_cast<unsigned>(model.board->moves));
  line(screen, fui::makeRect(body.x, static_cast<int16_t>(mid + 6), body.width, 36), detail, fui::TextAlign::Center);
}

}  // namespace

Geometry geometry(const fui::DeviceContext& device) {
  Geometry g;
  g.left = kSide;
  g.pitch = static_cast<int16_t>((device.width - kSide * 2 + kGap) / fc::kCascades);
  g.cardW = static_cast<int16_t>(g.pitch - kGap);
  g.cardH = static_cast<int16_t>(g.cardW * 3 / 2);
  // Right under the header rule, as Solitaire does: the columns need the room.
  g.topY = static_cast<int16_t>(toybox::kChromeHeight + toybox::kGutter);
  g.cascadeY = static_cast<int16_t>(g.topY + g.cardH + toybox::kGutter);
  const int16_t bottom = static_cast<int16_t>(device.height - toybox::kMargin);
  g.undo = fui::makeRect(static_cast<int16_t>(device.width - toybox::kMargin - kUndoW),
                         static_cast<int16_t>(bottom - toybox::kPillHeight), kUndoW, toybox::kPillHeight);
  g.status = fui::makeRect(toybox::kMargin, g.undo.y,
                           static_cast<int16_t>(g.undo.x - toybox::kGutter - toybox::kMargin), toybox::kPillHeight);
  g.cascadeBottom = static_cast<int16_t>(g.undo.y - toybox::kGutter);
  g.area = fui::makeRect(0, g.topY, device.width, static_cast<int16_t>(g.cascadeBottom - g.topY));
  return g;
}

int16_t fanStep(const Geometry& g, const int height) {
  if (height <= 1) return kMaxStep;
  const int room = (g.cascadeBottom - g.cascadeY - g.cardH) / (height - 1);
  return static_cast<int16_t>(room < kMaxStep ? room : kMaxStep);
}

fui::Rect cardRect(const Geometry& g, const int place, const int index, const int height) {
  int column = place;
  int16_t y = g.topY;
  if (place >= fc::kFirstFoundation) {
    column = foundationColumn(place);
  } else if (place >= fc::kFirstCell) {
    column = place - fc::kFirstCell;
  } else {
    y = static_cast<int16_t>(g.cascadeY + index * fanStep(g, height));
  }
  return fui::makeRect(static_cast<int16_t>(g.left + column * g.pitch), y, g.cardW, g.cardH);
}

Hit placeAt(const Geometry& g, const fc::Board& board, const int x, const int y) {
  Hit hit;
  if (x < g.left || y < g.topY || y >= g.cascadeBottom) return hit;
  const int column = (x - g.left) / g.pitch;
  if (column >= fc::kCascades) return hit;
  if (y < g.topY + g.cardH) {
    hit.place = column < 4 ? fc::kFirstCell + column : fc::kFirstFoundation + (column - 4);
    return hit;
  }
  if (y < g.cascadeY) return hit;
  hit.place = column;
  const int h = board.heights[column];
  // The top-most card under the point; below the last card, the last card.
  for (int i = h - 1; i >= 0; --i) {
    const fui::Rect r = cardRect(g, column, i, h);
    if (y >= r.y) {
      hit.index = i;
      break;
    }
  }
  return hit;
}

void build(toybox::Screen& screen, const Model& model) {
  if (model.board == nullptr) return;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::Board:
      buildBoard(screen, model);
      return;
    case View::HowTo:
      buildHowTo(screen);
      return;
    case View::Result:
      buildResult(screen, model);
      return;
  }
}

}  // namespace freecellui
