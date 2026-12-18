// FORK CHANGE (CrossRetro): Mancala's screens. See MancalaScreens.h.

#include "MancalaScreens.h"

#include <cstdio>

#include "../ui/ToyboxBackChrome.h"

namespace mancalaui {

namespace {

namespace m = mancala;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);
const fui::Paint kPaper = fui::Paint::solid(fui::Color::White);

// Space between the holes.
constexpr int16_t kGap = 8;
constexpr uint8_t kPitStroke = 3;
constexpr uint8_t kStoreStroke = 4;
constexpr uint8_t kPitRadius = 14;
constexpr uint8_t kStoreRadius = 20;
// A menu row in landscape, where six rows of the usual height do not fit.
constexpr int16_t kLandscapeRow = 48;

// Text centred top to bottom in `area`, as well as across.
void centredText(toybox::Screen& screen, const fui::Rect& area, const char* text, const fui::FontId font,
                 const fui::Color color = fui::Color::Black) {
  fui::TextStyle style;
  style.font = font;
  style.align = fui::TextAlign::Center;
  style.color = color;
  const int16_t lh = screen.target().lineHeight(font);
  const int16_t y = static_cast<int16_t>(area.y + (area.height > lh ? (area.height - lh) / 2 : 0));
  screen.target().text(fui::makeRect(area.x, y, area.width, lh), text, style);
}

// The biggest of the three faces whose line fits `height`, so a number shrinks
// with its pit (the menu's small board) instead of spilling out of it.
fui::FontId fitFont(toybox::Screen& screen, const int16_t height) {
  if (screen.target().lineHeight(toybox::kDisplayFont) <= height) return toybox::kDisplayFont;
  if (screen.target().lineHeight(toybox::kUiFont) <= height) return toybox::kUiFont;
  return toybox::kTileFont;
}

// Up to kMaxDots seeds as dots, five to a row, centred in `area`.
void drawDots(toybox::Screen& screen, const fui::Rect& area, const int seeds) {
  const int n = seeds > kMaxDots ? 0 : seeds;
  if (n <= 0) return;
  constexpr int kColumns = 5;
  const int rows = (n + kColumns - 1) / kColumns;
  // As big as the rows in use allow, so a pit of four has dots a small child
  // can count, not specks.
  int16_t pitch = static_cast<int16_t>(area.width / kColumns);
  const int16_t byHeight = static_cast<int16_t>(area.height / rows);
  if (byHeight < pitch) pitch = byHeight;
  if (pitch > 24) pitch = 24;
  int16_t radius = static_cast<int16_t>(pitch * 3 / 10);
  if (radius < 2) radius = 2;
  const int16_t blockH = static_cast<int16_t>(rows * pitch);
  const int16_t top = static_cast<int16_t>(area.y + (area.height - blockH) / 2);
  for (int i = 0; i < n; ++i) {
    const int row = i / kColumns;
    const int inRow = row == rows - 1 ? n - row * kColumns : kColumns;
    const int col = i % kColumns;
    const int16_t rowW = static_cast<int16_t>(inRow * pitch);
    const int16_t left = static_cast<int16_t>(area.x + (area.width - rowW) / 2);
    toybox::disc(screen, static_cast<int16_t>(left + col * pitch + pitch / 2),
                 static_cast<int16_t>(top + row * pitch + pitch / 2), radius, fui::Color::Black);
  }
}

void drawPit(toybox::Screen& screen, const fui::Rect& r, const int seeds, const bool last) {
  screen.target().fill(r, kPaper);
  screen.target().stroke(r, kInk, kPitStroke, kPitRadius);
  if (last) toybox::bracket(screen, r, static_cast<int16_t>((r.width < r.height ? r.width : r.height) / 4), 4);
  char text[12];
  std::snprintf(text, sizeof(text), "%d", seeds);
  const fui::Rect inner = r.inset(fui::Insets{6, 8, 6, 8});
  if (r.width >= r.height) {
    // A wide pit: the number on the left, the dots on the right.
    const int16_t numW = static_cast<int16_t>(inner.width * 2 / 5);
    centredText(screen, fui::makeRect(inner.x, inner.y, numW, inner.height), text, fitFont(screen, inner.height));
    drawDots(screen,
             fui::makeRect(static_cast<int16_t>(inner.x + numW), inner.y, static_cast<int16_t>(inner.width - numW),
                           inner.height),
             seeds);
  } else {
    // A tall pit: the number above, the dots below.
    const int16_t numH = static_cast<int16_t>(inner.height * 2 / 5);
    centredText(screen, fui::makeRect(inner.x, inner.y, inner.width, numH), text, fitFont(screen, numH));
    drawDots(screen,
             fui::makeRect(inner.x, static_cast<int16_t>(inner.y + numH), inner.width,
                           static_cast<int16_t>(inner.height - numH)),
             seeds);
  }
}

void drawStore(toybox::Screen& screen, const fui::Rect& r, const int seeds, const char* label, const bool last) {
  screen.target().fill(r, kPaper);
  screen.target().stroke(r, kInk, kStoreStroke, kStoreRadius);
  if (last) toybox::bracket(screen, r, static_cast<int16_t>((r.width < r.height ? r.width : r.height) / 4), 4);
  char text[12];
  std::snprintf(text, sizeof(text), "%d", seeds);
  const fui::Rect inner = r.inset(fui::Insets{6, 8, 6, 8});
  if (label == nullptr) {
    centredText(screen, inner, text, fitFont(screen, inner.height));
    return;
  }
  if (r.width >= r.height) {
    // Wide: the name on the left, the count on the right.
    const int16_t half = static_cast<int16_t>(inner.width / 2);
    centredText(screen, fui::makeRect(inner.x, inner.y, half, inner.height), label, toybox::kUiFont);
    centredText(screen,
                fui::makeRect(static_cast<int16_t>(inner.x + half), inner.y, static_cast<int16_t>(inner.width - half),
                              inner.height),
                text, toybox::kDisplayFont);
  } else {
    // Tall: the name above the count.
    const int16_t third = static_cast<int16_t>(inner.height / 3);
    centredText(screen, fui::makeRect(inner.x, inner.y, inner.width, third), label, toybox::kTileFont);
    centredText(screen,
                fui::makeRect(inner.x, static_cast<int16_t>(inner.y + third), inner.width,
                              static_cast<int16_t>(inner.height - third)),
                text, toybox::kDisplayFont);
  }
}

// The whole board in `r`. With a model, the player's pits take taps on their
// turn; without one (the menu and the result) it is a picture.
void drawBoard(toybox::Screen& screen, const fui::Rect& r, const m::State& state, const uint8_t viewer,
               const Model* model, const bool labels) {
  const m::Game& game = state.game;
  for (int hole = 0; hole < m::kHoles; ++hole) {
    const fui::Rect box = holeRect(r, hole, viewer);
    const bool last = hole == game.lastHole;
    if (m::isStore(hole)) {
      drawStore(screen, box, game.holes[hole], labels ? sideLabel(state, m::sideOf(hole)) : nullptr, last);
      continue;
    }
    drawPit(screen, box, game.holes[hole], last);
    if (model != nullptr && model->awaitingTap && m::legal(game, hole)) {
      screen.frame().hit(box, ActionPit, static_cast<int16_t>(hole));
    }
  }
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  if (action == fui::NO_ACTION) button.borderEdges = fui::EdgesNone;
  screen.button(button, rect);
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "MANCALA", ActionBack);
  const m::State& state = *model.state;
  const bool resume = m::inProgress(state);

  char progress[32];
  std::snprintf(progress, sizeof(progress), "%sMOVE %d", state.twoPlayers ? "2 PLAYERS, " : "", state.game.moves + 1);

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : "PLAY";
  rows[0].subtitle = resume ? progress : "AGAINST THE DEVICE";
  rows[1].label = "NEW GAME";
  rows[1].subtitle = state.nextHuman == 0 ? "YOU GO FIRST" : "THE DEVICE GOES FIRST";
  rows[2].label = "2 PLAYERS";
  rows[2].subtitle = "PASS AND PLAY";
  rows[3].label = "WHO GOES FIRST";
  rows[3].value = state.nextHuman == 0 ? "YOU" : "DEVICE";
  rows[4].label = "LEVEL";
  rows[4].value = levelLabel(state.level);
  rows[5].label = "HOW TO PLAY";
  for (int i = 0; i < static_cast<int>(MenuRow::Count); ++i) rows[i].actionValue = static_cast<int16_t>(i);

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  int16_t rowHeight = toybox::kRowHeight;
  int16_t rowGap = toybox::kGutter / 2;
  const fui::DeviceContext device = screen.device();
  if (device.width > device.height) {
    rowHeight = kLandscapeRow;
    rowGap = 4;
    list.rowHeight = rowHeight;
    list.rowGap = rowGap;
    for (auto& row : rows) row.subtitle = nullptr;
  }
  const int16_t listHeight = static_cast<int16_t>(count * rowHeight + (count - 1) * rowGap + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = static_cast<int16_t>(content.bottom() - listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  // The board as the ornament, wide and low, when there is room above the rows.
  const int16_t room = static_cast<int16_t>(listTop - content.y - toybox::kGutter * 2);
  if (room < 90) return;
  int16_t h = room > 150 ? 150 : room;
  int16_t w = static_cast<int16_t>(content.width);
  if (w > h * 4) w = static_cast<int16_t>(h * 4);
  const fui::Rect ornament = fui::makeRect(static_cast<int16_t>(content.x + (content.width - w) / 2),
                                           static_cast<int16_t>(content.y + (room - h) / 2 + toybox::kGutter), w, h);
  drawBoard(screen, ornament, state, state.twoPlayers ? 0 : state.human, nullptr, false);
}

void buildHowTo(toybox::Screen& screen, const Model& model) {
  static const char* const kPages[kHowToPages] = {
      "EACH SIDE HAS SIX PITS AND A STORE. YOUR PITS ARE THE ONES NEAREST YOU, AND YOUR STORE IS AT THE END OF "
      "THEM.\n\nTAP ONE OF YOUR PITS. ITS SEEDS ARE SOWN ONE AT A TIME INTO THE NEXT PITS, GOING ROUND THE "
      "BOARD: INTO YOUR STORE, BUT NEVER INTO THE OTHER ONE.\n\nTHE NUMBER IN A PIT IS HOW MANY SEEDS IT HAS.",
      "IF YOUR LAST SEED LANDS IN YOUR STORE, YOU GO AGAIN.\n\nIF IT LANDS IN AN EMPTY PIT OF YOURS, YOU TAKE IT "
      "AND EVERY SEED IN THE PIT ACROSS, INTO YOUR STORE.\n\nWHEN ONE SIDE HAS NO SEEDS LEFT, THE GAME ENDS AND "
      "THE OTHER SIDE KEEPS ITS OWN. THE MOST SEEDS IN A STORE WINS.",
  };
  const int page = model.howToPage < 0 ? 0 : (model.howToPage >= kHowToPages ? kHowToPages - 1 : model.howToPage);
  char title[40];
  std::snprintf(title, sizeof(title), "HOW TO PLAY %d/%d", page + 1, kHowToPages);
  toybox::backChrome(screen, title, ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), page + 1 < kHowToPages ? "NEXT" : "GOT IT",
       ActionHowToNext);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 18;
  screen.target().text(screen.body(), kPages[page], body);
}

void buildBoard(toybox::Screen& screen, const Model& model) {
  const m::State& state = *model.state;
  toybox::backChrome(screen, "MANCALA", ActionBack, state.twoPlayers ? "2 PLAYERS" : levelLabel(state.level));
  const Layout layout = layoutFor(screen.device());
  char status[48];
  pill(screen, layout.bar, statusLabel(model, status, sizeof(status)), fui::NO_ACTION);
  drawBoard(screen, layout.board, state, model.viewer, &model, true);
  if (model.saveFailed) {
    fui::TextStyle small;
    small.font = toybox::kTileFont;
    small.align = fui::TextAlign::Center;
    screen.target().text(fui::makeRect(layout.bar.x, static_cast<int16_t>(layout.bar.y - 24), layout.bar.width, 22),
                         "COULD NOT SAVE TO THE CARD", small);
  }
}

void buildResult(toybox::Screen& screen, const Model& model) {
  const m::State& state = *model.state;
  toybox::backChrome(screen, headline(state), ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "DONE", ActionDone);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "PLAY AGAIN", ActionAgain);
  const uint8_t seat = state.twoPlayers ? 0 : state.human;
  char score[48];
  std::snprintf(score, sizeof(score), "%s %d, %s %d", sideLabel(state, seat), state.game.holes[m::storeOf(seat)],
                sideLabel(state, m::other(seat)), state.game.holes[m::storeOf(m::other(seat))]);
  fui::TextStyle line;
  line.font = toybox::kUiFont;
  line.align = fui::TextAlign::Center;
  screen.target().text(screen.takeTop(30), score, line);
  const fui::Rect area = screen.body();
  drawBoard(screen, area.inset(fui::Insets{toybox::kGutter, 0, toybox::kGutter, 0}), state, seat, nullptr, true);
}

}  // namespace

Layout layoutFor(const fui::DeviceContext& device) {
  Layout out;
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  out.bar = fui::makeRect(static_cast<int16_t>(toybox::kMargin),
                          static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight),
                          static_cast<int16_t>(device.width - toybox::kMargin * 2), toybox::kPillHeight);
  out.board = fui::makeRect(static_cast<int16_t>(toybox::kMargin), top,
                            static_cast<int16_t>(device.width - toybox::kMargin * 2),
                            static_cast<int16_t>(out.bar.y - toybox::kGutter * 2 - top));
  return out;
}

fui::Rect holeRect(const fui::Rect& board, const int hole, const uint8_t viewer) {
  if (hole < 0 || hole >= m::kHoles) return fui::Rect{};
  const bool mine = m::sideOf(hole) == viewer;
  const int i = m::isStore(hole) ? -1 : hole % (m::kPits + 1);
  if (board.height > board.width) {
    // Tall: their store across the top, yours across the bottom; your pits
    // down the left column, theirs up the right.
    const int16_t storeH = static_cast<int16_t>(board.height / 8);
    if (i < 0) {
      const int16_t y = mine ? static_cast<int16_t>(board.bottom() - storeH) : board.y;
      return fui::makeRect(board.x, y, board.width, storeH);
    }
    const int16_t pitsTop = static_cast<int16_t>(board.y + storeH + kGap);
    const int16_t pitsH = static_cast<int16_t>(board.height - 2 * (storeH + kGap));
    const int16_t rowH = static_cast<int16_t>((pitsH + kGap) / m::kPits);
    const int16_t colW = static_cast<int16_t>((board.width - kGap) / 2);
    const int row = mine ? i : m::kPits - 1 - i;
    const int16_t x = mine ? board.x : static_cast<int16_t>(board.right() - colW);
    return fui::makeRect(x, static_cast<int16_t>(pitsTop + row * rowH), colW, static_cast<int16_t>(rowH - kGap));
  }
  // Wide: their store on the left, yours on the right; your pits along the
  // bottom row, theirs along the top.
  const int16_t storeW = static_cast<int16_t>(board.width / 9);
  if (i < 0) {
    const int16_t x = mine ? static_cast<int16_t>(board.right() - storeW) : board.x;
    return fui::makeRect(x, board.y, storeW, board.height);
  }
  const int16_t pitsLeft = static_cast<int16_t>(board.x + storeW + kGap);
  const int16_t pitsW = static_cast<int16_t>(board.width - 2 * (storeW + kGap));
  const int16_t colW = static_cast<int16_t>((pitsW + kGap) / m::kPits);
  const int16_t rowH = static_cast<int16_t>((board.height - kGap) / 2);
  const int col = mine ? i : m::kPits - 1 - i;
  const int16_t y = mine ? static_cast<int16_t>(board.bottom() - rowH) : board.y;
  return fui::makeRect(static_cast<int16_t>(pitsLeft + col * colW), y, static_cast<int16_t>(colW - kGap), rowH);
}

const char* levelLabel(const mancala::Level level) {
  switch (level) {
    case mancala::Level::Easy:
      return "EASY";
    case mancala::Level::Normal:
      return "NORMAL";
    default:
      return "HARD";
  }
}

const char* sideLabel(const mancala::State& state, const uint8_t side) {
  if (state.twoPlayers) return side == 0 ? "PLAYER 1" : "PLAYER 2";
  return side == state.human ? "YOU" : "DEVICE";
}

const char* headline(const mancala::State& state) {
  switch (state.game.outcome) {
    case mancala::Outcome::Side0Wins:
    case mancala::Outcome::Side1Wins: {
      const uint8_t winner = state.game.outcome == mancala::Outcome::Side0Wins ? 0 : 1;
      if (state.twoPlayers) return winner == 0 ? "PLAYER 1 WINS" : "PLAYER 2 WINS";
      return winner == state.human ? "YOU WIN" : "THE DEVICE WINS";
    }
    case mancala::Outcome::Draw:
      return "A DRAW";
    default:
      return "MANCALA";
  }
}

const char* statusLabel(const Model& model, char* buffer, const int size) {
  const m::State& state = *model.state;
  const m::Game& game = state.game;
  const bool again = game.moves > 0 && game.lastEvent == m::Event::Again && game.lastMover == game.turn;
  const bool took = game.moves > 0 && game.lastEvent == m::Event::Capture;
  if (state.twoPlayers) {
    const char* who = game.turn == 0 ? "PLAYER 1" : "PLAYER 2";
    if (again) {
      std::snprintf(buffer, static_cast<size_t>(size), "%s, GO AGAIN!", who);
    } else if (took) {
      std::snprintf(buffer, static_cast<size_t>(size), "%s TOOK %d. %s", game.lastMover == 0 ? "P1" : "P2",
                    game.lastTaken, who);
    } else {
      std::snprintf(buffer, static_cast<size_t>(size), "%s: TAP A PIT", who);
    }
    return buffer;
  }
  if (!model.awaitingTap) {
    if (took && game.lastMover == state.human) {
      std::snprintf(buffer, static_cast<size_t>(size), "YOU TOOK %d! THINKING", game.lastTaken);
      return buffer;
    }
    return again ? "THE DEVICE GOES AGAIN" : "THINKING";
  }
  if (again) return "GO AGAIN!";
  if (took && game.lastMover != state.human) {
    std::snprintf(buffer, static_cast<size_t>(size), "THE DEVICE TOOK %d. YOUR TURN", game.lastTaken);
    return buffer;
  }
  return "YOUR TURN: TAP A PIT";
}

void build(toybox::Screen& screen, const Model& model) {
  if (model.state == nullptr) return;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::HowTo:
      buildHowTo(screen, model);
      return;
    case View::Board:
      buildBoard(screen, model);
      return;
    case View::Result:
      buildResult(screen, model);
      return;
  }
}

}  // namespace mancalaui
