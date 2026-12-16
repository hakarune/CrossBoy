#include "OthelloScreens.h"

#include <cstdio>

#include "../ui/ToyboxBackChrome.h"

namespace othelloui {

namespace {

namespace o = othello;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);
const fui::Paint kPaper = fui::Paint::solid(fui::Color::White);

constexpr int16_t kCountLine = 30;

bool wide(const fui::DeviceContext& device) { return device.width > device.height; }

void countLine(toybox::Screen& screen, const fui::Rect& band, const o::Game& game) {
  char line[48];
  std::snprintf(line, sizeof(line), "BLACK %d    WHITE %d", o::discs(game, o::kBlack), o::discs(game, o::kWhite));
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = fui::TextAlign::Center;
  screen.target().text(band, line, style);
}

// One board at any size: the play screen, the menu's ornament and the result.
// `hints` marks the squares the player may take, and is zero everywhere else.
void drawBoard(toybox::Screen& screen, const fui::Rect& r, const o::Game& game, const uint64_t hints) {
  const int16_t cell = static_cast<int16_t>(r.width / o::kSide);
  screen.target().fill(r, kPaper);
  for (int i = 1; i < o::kSide; ++i) {
    const int16_t at = static_cast<int16_t>(i * cell);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(r.x + at), r.y, toybox::kHairline, r.height), kInk);
    screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.y + at), r.width, toybox::kHairline), kInk);
  }
  const int16_t radius = static_cast<int16_t>(cell * 2 / 5);
  const int16_t weight = static_cast<int16_t>(cell / 12 < 2 ? 2 : cell / 12);
  for (int n = 0; n < o::kSquares; ++n) {
    const int16_t cx = static_cast<int16_t>(r.x + (n % o::kSide) * cell + cell / 2);
    const int16_t cy = static_cast<int16_t>(r.y + (n / o::kSide) * cell + cell / 2);
    if (game.board[n] == o::kBlack) {
      toybox::disc(screen, cx, cy, radius, fui::Color::Black);
    } else if (game.board[n] == o::kWhite) {
      toybox::ring(screen, cx, cy, radius, weight, fui::Color::Black, fui::Color::White);
    } else if ((hints >> n) & 1u) {
      // A legal square: a small dot, so the move list is visible at a glance
      // without competing with the discs.
      toybox::disc(screen, cx, cy, static_cast<int16_t>(cell / 10 < 3 ? 3 : cell / 10), fui::Color::Black);
    }
  }
  // The last disc placed, marked by a notch in its square's corner, so "what
  // did the device just play" has an answer.
  if (game.lastSquare >= 0 && game.lastSquare < o::kSquares) {
    const int16_t x = static_cast<int16_t>(r.x + (game.lastSquare % o::kSide) * cell + 3);
    const int16_t y = static_cast<int16_t>(r.y + (game.lastSquare / o::kSide) * cell + 3);
    const int16_t notch = static_cast<int16_t>(cell / 5 < 4 ? 4 : cell / 5);
    screen.target().fill(fui::makeRect(x, y, notch, static_cast<int16_t>(weight + 1)), kInk);
    screen.target().fill(fui::makeRect(x, y, static_cast<int16_t>(weight + 1), notch), kInk);
  }
  screen.target().stroke(
      fui::makeRect(static_cast<int16_t>(r.x - toybox::kFrame), static_cast<int16_t>(r.y - toybox::kFrame),
                    static_cast<int16_t>(r.width + toybox::kFrame * 2),
                    static_cast<int16_t>(r.height + toybox::kFrame * 2)),
      kInk, toybox::kFrame);
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  if (action == fui::NO_ACTION) button.borderEdges = fui::EdgesNone;
  screen.button(button, rect);
}

const char* statusLabel(const o::State& state, const bool awaitingTap) {
  const o::Game& game = state.game;
  if (state.twoPlayers) {
    if (game.turn == o::kWhite) return game.passed ? "BLACK HAS NO MOVE. WHITE AGAIN" : "WHITE TO PLAY";
    return game.passed ? "WHITE HAS NO MOVE. BLACK AGAIN" : "BLACK TO PLAY";
  }
  if (awaitingTap) return game.passed ? "THE DEVICE PASSED. YOUR TURN" : "YOUR TURN";
  return game.passed ? "YOU HAVE NO MOVE. THE DEVICE PLAYS" : "THINKING";
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "OTHELLO", ActionBack);
  const o::State& state = *model.state;
  const bool resume = o::inProgress(state);

  char progress[48];
  if (state.twoPlayers) {
    std::snprintf(progress, sizeof(progress), "BLACK %d    WHITE %d", o::discs(state.game, o::kBlack),
                  o::discs(state.game, o::kWhite));
  } else {
    std::snprintf(progress, sizeof(progress), "YOU %d    DEVICE %d", o::discs(state.game, state.human),
                  o::discs(state.game, o::other(state.human)));
  }
  char nextSide[24];
  std::snprintf(nextSide, sizeof(nextSide), "YOU PLAY %s", colourLabel(state.nextHuman));

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = resume ? "CONTINUE" : "PLAY";
  rows[0].subtitle = resume ? progress : nullptr;
  rows[1].label = "NEW GAME";
  rows[1].subtitle = nextSide;
  rows[2].label = "2 PLAYERS";
  rows[2].subtitle = "PASS AND PLAY";
  rows[3].label = "YOUR COLOUR";
  rows[3].value = colourLabel(state.nextHuman);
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
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const int16_t listTop = static_cast<int16_t>(content.bottom() - listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  // The game in progress as the ornament, when there is room above the rows.
  int16_t side = static_cast<int16_t>(listTop - content.y - toybox::kGutter * 2 - toybox::kFrame * 2);
  if (side > 200) side = 200;
  side = static_cast<int16_t>(side / o::kSide * o::kSide);
  if (side < 96) return;
  drawBoard(screen,
            fui::makeRect(static_cast<int16_t>(content.x + (content.width - side) / 2),
                          static_cast<int16_t>(content.y + (listTop - content.y - side) / 2), side, side),
            state.game, 0);
}

void buildHowTo(toybox::Screen& screen) {
  toybox::backChrome(screen, "HOW TO PLAY", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "GOT IT", ActionDone);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 14;
  screen.target().text(screen.body(),
                       "TAP A SQUARE TO PLACE A DISC. A MOVE MUST TRAP A LINE OF YOUR OPPONENT'S DISCS BETWEEN "
                       "THE NEW DISC AND ONE OF YOURS, ACROSS, DOWN OR DIAGONALLY. EVERY TRAPPED DISC TURNS TO "
                       "YOUR COLOUR.\n\nDOTS SHOW WHERE YOU CAN PLAY. WITH NO MOVE YOU PASS. THE GAME ENDS WHEN "
                       "NEITHER SIDE CAN MOVE, AND THE MOST DISCS WINS.\n\nBLACK MOVES FIRST. CORNERS CAN NEVER "
                       "BE TAKEN BACK.",
                       body);
}

void buildBoard(toybox::Screen& screen, const Model& model) {
  const o::State& state = *model.state;
  toybox::backChrome(screen, "OTHELLO", ActionBack, state.twoPlayers ? "2 PLAYERS" : levelLabel(state.level));
  const fui::DeviceContext device = screen.device();
  const fui::Rect board = boardRect(device);

  if (wide(device)) {
    const int16_t left = static_cast<int16_t>(board.right() + toybox::kFrame + toybox::kGutter * 2);
    const int16_t width = static_cast<int16_t>(device.width - toybox::kMargin - left);
    countLine(screen, fui::makeRect(left, board.y, width, kCountLine), state.game);
    pill(screen,
         fui::makeRect(left, static_cast<int16_t>(board.bottom() - toybox::kPillHeight), width, toybox::kPillHeight),
         statusLabel(state, model.awaitingTap), fui::NO_ACTION);
  } else {
    countLine(screen, fui::makeRect(board.x, static_cast<int16_t>(toybox::kBodyTop), board.width, kCountLine),
              state.game);
    pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), statusLabel(state, model.awaitingTap),
         fui::NO_ACTION);
  }
  if (model.saveFailed) {
    fui::TextStyle small;
    small.font = toybox::kTileFont;
    small.align = fui::TextAlign::Center;
    screen.target().text(
        fui::makeRect(board.x, static_cast<int16_t>(board.bottom() + toybox::kFrame + 6), board.width, 24),
        "COULD NOT SAVE TO THE CARD", small);
  }

  drawBoard(screen, board, state.game, model.awaitingTap ? o::legalMoves(state.game) : 0);
  // Registered only while the player is to move, so a tap on the device's
  // turn takes nothing and repaints nothing.
  if (model.awaitingTap) screen.frame().hit(board, ActionBoard, 0);
}

void buildResult(toybox::Screen& screen, const Model& model) {
  const o::State& state = *model.state;
  toybox::backChrome(screen, headline(state), ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "DONE", ActionDone);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "PLAY AGAIN", ActionAgain);
  countLine(screen, screen.takeTop(kCountLine), state.game);
  const fui::Rect area = screen.body();
  int16_t side = static_cast<int16_t>(area.height - toybox::kGutter * 2 - toybox::kFrame * 2);
  if (side > area.width - toybox::kFrame * 2) side = static_cast<int16_t>(area.width - toybox::kFrame * 2);
  if (side > 384) side = 384;
  side = static_cast<int16_t>(side / o::kSide * o::kSide);
  if (side < 96) return;
  drawBoard(screen,
            fui::makeRect(static_cast<int16_t>(area.x + (area.width - side) / 2),
                          static_cast<int16_t>(area.y + (area.height - side) / 2), side, side),
            state.game, 0);
}

}  // namespace

fui::Rect boardRect(const fui::DeviceContext& device) {
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  if (wide(device)) {
    int16_t side = static_cast<int16_t>(device.height - toybox::kMargin - top - toybox::kFrame * 2);
    side = static_cast<int16_t>(side / o::kSide * o::kSide);
    return fui::makeRect(static_cast<int16_t>(toybox::kMargin + toybox::kFrame),
                         static_cast<int16_t>(top + toybox::kFrame), side, side);
  }
  // Portrait: the count line, then the board, then the status capsule.
  const int16_t room = static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight -
                                            toybox::kGutter * 3 - top - kCountLine - toybox::kFrame * 2);
  int16_t side = static_cast<int16_t>(device.width - toybox::kMargin * 2 - toybox::kFrame * 2);
  if (side > room) side = room;
  side = static_cast<int16_t>(side / o::kSide * o::kSide);
  return fui::makeRect(static_cast<int16_t>((device.width - side) / 2),
                       static_cast<int16_t>(top + kCountLine + toybox::kFrame + toybox::kGutter / 2), side, side);
}

fui::Rect squareRect(const fui::DeviceContext& device, const int square) {
  const fui::Rect board = boardRect(device);
  const int16_t cell = static_cast<int16_t>(board.width / o::kSide);
  return fui::makeRect(static_cast<int16_t>(board.x + (square % o::kSide) * cell),
                       static_cast<int16_t>(board.y + (square / o::kSide) * cell), cell, cell);
}

int squareAt(const fui::DeviceContext& device, const int x, const int y) {
  const fui::Rect board = boardRect(device);
  if (x < board.x || y < board.y || x >= board.right() || y >= board.bottom()) return o::kNoSquare;
  const int cell = board.width / o::kSide;
  if (cell <= 0) return o::kNoSquare;
  return ((y - board.y) / cell) * o::kSide + (x - board.x) / cell;
}

const char* levelLabel(const othello::Level level) {
  switch (level) {
    case othello::Level::Easy:
      return "EASY";
    case othello::Level::Normal:
      return "NORMAL";
    case othello::Level::Hard:
      return "HARD";
  }
  return "NORMAL";
}

const char* colourLabel(const uint8_t colour) { return colour == othello::kWhite ? "WHITE" : "BLACK"; }

const char* headline(const othello::State& state) {
  if (state.twoPlayers) {
    const int black = othello::discs(state.game, othello::kBlack);
    const int white = othello::discs(state.game, othello::kWhite);
    return black > white ? "BLACK WINS" : (white > black ? "WHITE WINS" : "A DRAW");
  }
  const int mine = othello::discs(state.game, state.human);
  const int theirs = othello::discs(state.game, othello::other(state.human));
  if (mine > theirs) return "YOU WIN";
  if (theirs > mine) return "THE DEVICE WINS";
  return "A DRAW";
}

void build(toybox::Screen& screen, const Model& model) {
  if (model.state == nullptr) return;
  switch (model.view) {
    case View::Menu:
      buildMenu(screen, model);
      return;
    case View::HowTo:
      buildHowTo(screen);
      return;
    case View::Board:
      buildBoard(screen, model);
      return;
    case View::Result:
      buildResult(screen, model);
      return;
  }
}

}  // namespace othelloui
