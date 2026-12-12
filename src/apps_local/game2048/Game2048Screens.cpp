#include "Game2048Screens.h"

#include <cstdio>

#include "../ui/ToyboxBackChrome.h"

namespace g2048ui {

namespace {

namespace g = game2048;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);
const fui::Paint kPaper = fui::Paint::solid(fui::Color::White);

constexpr int16_t kScoreLine = 30;
// The direction cross: three rows of buttons, the middle row split in two.
constexpr int16_t kPadButtonW = 136;
constexpr int16_t kPadButtonH = 48;
constexpr int16_t kPadGap = 6;
constexpr int16_t kPadHeight = kPadButtonH * 3 + kPadGap * 2;

bool wide(const fui::DeviceContext& device) { return device.width > device.height; }

// 20 digits is the widest a uint64 prints; "SCORE " and "BEST " in front.
constexpr int kNumberChars = 21;

void formatValue(char* out, const size_t size, const uint8_t exponent) {
  std::snprintf(out, size, "%llu", static_cast<unsigned long long>(uint64_t{1} << exponent));
}

// The largest face the value fits in, so 2 and 2048 both fill their tile.
fui::FontId fittedFont(toybox::Screen& screen, const char* text, const int16_t width) {
  const fui::FontId ladder[] = {toybox::kDisplayFont, toybox::kUiFont, toybox::kTileFont};
  fui::TextStyle style;
  for (const fui::FontId font : ladder) {
    style.font = font;
    if (screen.target().measureText(font, text, style).width <= width) return font;
  }
  return toybox::kTileFont;
}

// One board, at any size. Shared by the play screen, the menu's ornament and
// the result screen, so a position cannot be drawn two ways.
void drawBoard(toybox::Screen& screen, const fui::Rect& r, const g::State& state) {
  const int16_t cell = static_cast<int16_t>(r.width / 4);
  screen.target().fill(r, kPaper);
  const int16_t inset = static_cast<int16_t>(cell / 20 < 3 ? 3 : cell / 20);
  for (int n = 0; n < 16; ++n) {
    const fui::Rect square = fui::makeRect(static_cast<int16_t>(r.x + (n % 4) * cell),
                                           static_cast<int16_t>(r.y + (n / 4) * cell), cell, cell);
    screen.target().stroke(square, kInk, toybox::kHairline);
    const uint8_t exponent = state.cells[n];
    if (exponent == 0) continue;
    const fui::Rect tile =
        fui::makeRect(static_cast<int16_t>(square.x + inset), static_cast<int16_t>(square.y + inset),
                      static_cast<int16_t>(cell - inset * 2), static_cast<int16_t>(cell - inset * 2));
    // Weight climbs with the value: an outline for 2 and 4, a heavy frame for
    // 8 to 64, solid ink from 128 up, so the big tiles read across the room.
    const bool dark = exponent >= 7;
    if (dark) {
      screen.target().fill(tile, kInk);
    } else {
      screen.target().stroke(tile, kInk, static_cast<uint8_t>(exponent >= 3 ? toybox::kFrame : 2));
    }
    char value[kNumberChars];
    formatValue(value, sizeof(value), exponent);
    fui::TextStyle style;
    style.font = fittedFont(screen, value, static_cast<int16_t>(tile.width - 8));
    style.align = fui::TextAlign::Center;
    style.color = dark ? fui::Color::White : fui::Color::Black;
    const int16_t line = screen.target().lineHeight(style.font);
    screen.target().text(fui::makeRect(tile.x, static_cast<int16_t>(tile.y + (tile.height - line) / 2), tile.width,
                                       line),
                         value, style);
  }
  screen.target().stroke(
      fui::makeRect(static_cast<int16_t>(r.x - toybox::kFrame), static_cast<int16_t>(r.y - toybox::kFrame),
                    static_cast<int16_t>(r.width + toybox::kFrame * 2),
                    static_cast<int16_t>(r.height + toybox::kFrame * 2)),
      kInk, toybox::kFrame);
}

void scoreLine(toybox::Screen& screen, const fui::Rect& band, const uint64_t score, const uint64_t best) {
  char line[2 * kNumberChars + 16];
  std::snprintf(line, sizeof(line), "SCORE %llu    BEST %llu", static_cast<unsigned long long>(score),
                static_cast<unsigned long long>(best));
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = fui::TextAlign::Center;
  screen.target().text(band, line, style);
}

void caption(toybox::Screen& screen, const fui::Rect& band, const char* text) {
  fui::TextStyle style;
  style.font = toybox::kTileFont;
  style.align = fui::TextAlign::Center;
  style.maxLines = 2;
  screen.target().text(band, text, style);
}

void pill(toybox::Screen& screen, const fui::Rect& rect, const char* label, const fui::ActionId action,
          const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  screen.button(button, rect);
}

void buildMenu(toybox::Screen& screen, const Model& model) {
  toybox::backChrome(screen, "2048", ActionBack);
  const g::State& state = *model.state;
  const fui::Rect top = screen.takeTop(kScoreLine);
  scoreLine(screen, top, state.score, model.best);

  const bool inProgress = state.moves > 0 && g::canMove(state);
  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[0].label = inProgress ? "CONTINUE" : "PLAY";
  rows[0].actionValue = static_cast<int16_t>(MenuRow::Continue);
  rows[1].label = "NEW GAME";
  rows[1].actionValue = static_cast<int16_t>(MenuRow::NewGame);
  rows[2].label = "HOW TO PLAY";
  rows[2].actionValue = static_cast<int16_t>(MenuRow::HowTo);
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

  // The game in progress as the ornament: the app's own material and data.
  const int16_t areaTop = static_cast<int16_t>(top.bottom() + toybox::kGutter + toybox::kFrame);
  int16_t side = static_cast<int16_t>(listTop - areaTop - toybox::kGutter * 2 - toybox::kFrame);
  if (side > 240) side = 240;
  side = static_cast<int16_t>(side / 4 * 4);
  if (side < 80) return;
  drawBoard(screen,
            fui::makeRect(static_cast<int16_t>(content.x + (content.width - side) / 2),
                          static_cast<int16_t>(areaTop + (listTop - areaTop - side) / 2), side, side),
            state);
}

void buildHowTo(toybox::Screen& screen) {
  toybox::backChrome(screen, "HOW TO PLAY", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "GOT IT", ActionMenu);
  const fui::Rect area = screen.body();
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 14;
  screen.target().text(area,
                       "SWIPE THE BOARD, OR TAP AN ARROW, TO SLIDE EVERY TILE THAT WAY. TWO TILES WITH THE SAME "
                       "NUMBER MERGE INTO ONE WORTH THEIR SUM, AND THE SUM IS ADDED TO YOUR SCORE.\n\nAFTER EVERY "
                       "MOVE A NEW 2 OR 4 APPEARS. MAKE A 2048 TILE TO WIN, THEN KEEP GOING FOR A HIGHER SCORE. THE "
                       "GAME ENDS WHEN NO SLIDE CAN CHANGE THE BOARD.\n\nYOUR GAME IS SAVED, SO YOU CAN LEAVE AT ANY "
                       "TIME AND PICK UP WHERE YOU STOPPED.",
                       body);
}

void buildConfirm(toybox::Screen& screen) {
  toybox::backChrome(screen, "NEW GAME", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "KEEP PLAYING", ActionMenu);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "START OVER", ActionConfirmNew);
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 4;
  const fui::Rect area = screen.body();
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 140),
                       "START A NEW GAME? THE BOARD YOU HAVE NOW IS LOST. YOUR BEST SCORE IS KEPT.", body);
}

void buildBoard(toybox::Screen& screen, const Model& model) {
  const g::State& state = *model.state;
  char right[kNumberChars];
  std::snprintf(right, sizeof(right), "%llu", static_cast<unsigned long long>(state.score));
  toybox::backChrome(screen, "2048", ActionBack, right);
  const fui::DeviceContext device = screen.device();
  const fui::Rect board = boardRect(device);
  const fui::Rect up = moveRect(device, g::Direction::Up);

  // The score line sits above the board in portrait, and above the pad in
  // landscape where the board takes the whole height.
  const fui::Rect scores =
      wide(device) ? fui::makeRect(static_cast<int16_t>(board.right() + toybox::kGutter * 2), board.y,
                                   static_cast<int16_t>(device.width - toybox::kMargin - board.right() -
                                                        toybox::kGutter * 2),
                                   kScoreLine)
                   : fui::makeRect(board.x, static_cast<int16_t>(toybox::kBodyTop), board.width, kScoreLine);
  scoreLine(screen, scores, state.score, model.best);
  if (model.saveFailed) {
    caption(screen, fui::makeRect(scores.x, static_cast<int16_t>(up.y - 24), scores.width, 22),
            "COULD NOT SAVE TO THE CARD");
  }

  drawBoard(screen, board, state);
  // Swipes are read by the activity against boardRect(); the four buttons are
  // the tap route, so the game never needs a gesture to play.
  pill(screen, up, "UP", ActionMove, static_cast<int16_t>(g::Direction::Up));
  pill(screen, moveRect(device, g::Direction::Left), "LEFT", ActionMove, static_cast<int16_t>(g::Direction::Left));
  pill(screen, moveRect(device, g::Direction::Right), "RIGHT", ActionMove,
       static_cast<int16_t>(g::Direction::Right));
  pill(screen, moveRect(device, g::Direction::Down), "DOWN", ActionMove, static_cast<int16_t>(g::Direction::Down));
}

void buildResult(toybox::Screen& screen, const Model& model) {
  const g::State& state = *model.state;
  const bool won = model.result == g::Result::Won;
  toybox::backChrome(screen, won ? "YOU MADE 2048" : "GAME OVER", ActionBack);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "MENU", ActionMenu);
  pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "NEW GAME", ActionNewGame);
  if (won && g::canMove(state)) {
    pill(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "KEEP PLAYING", ActionKeepPlaying);
  }
  const fui::Rect top = screen.takeTop(kScoreLine);
  scoreLine(screen, top, state.score, model.best);
  if (model.saveFailed) caption(screen, screen.takeTop(26), "COULD NOT SAVE TO THE CARD");
  const fui::Rect area = screen.body();
  int16_t side = static_cast<int16_t>(area.height - toybox::kGutter * 2 - toybox::kFrame * 2);
  if (side > area.width - toybox::kFrame * 2) side = static_cast<int16_t>(area.width - toybox::kFrame * 2);
  if (side > 320) side = 320;
  side = static_cast<int16_t>(side / 4 * 4);
  if (side < 80) return;
  drawBoard(screen,
            fui::makeRect(static_cast<int16_t>(area.x + (area.width - side) / 2),
                          static_cast<int16_t>(area.y + (area.height - side) / 2), side, side),
            state);
}

}  // namespace

fui::Rect boardRect(const fui::DeviceContext& device) {
  const int16_t top = static_cast<int16_t>(toybox::kBodyTop);
  const int16_t bottom = static_cast<int16_t>(device.height - toybox::kMargin);
  if (wide(device)) {
    // Landscape: the board takes the body's height on the left.
    int16_t side = static_cast<int16_t>(bottom - top - toybox::kFrame * 2);
    side = static_cast<int16_t>(side / 4 * 4);
    return fui::makeRect(static_cast<int16_t>(toybox::kMargin + toybox::kFrame),
                         static_cast<int16_t>(top + toybox::kFrame), side, side);
  }
  // Portrait: score line, board, pad, top to bottom.
  const int16_t room =
      static_cast<int16_t>(bottom - kPadHeight - toybox::kGutter * 2 - top - kScoreLine - toybox::kFrame * 2);
  int16_t side = static_cast<int16_t>(device.width - toybox::kMargin * 2 - toybox::kFrame * 2);
  if (side > room) side = room;
  side = static_cast<int16_t>(side / 4 * 4);
  return fui::makeRect(static_cast<int16_t>((device.width - side) / 2),
                       static_cast<int16_t>(top + kScoreLine + toybox::kFrame + toybox::kGutter / 2), side, side);
}

fui::Rect moveRect(const fui::DeviceContext& device, const game2048::Direction direction) {
  // The pad's centre column, and its top row.
  int16_t cx = static_cast<int16_t>(device.width / 2);
  int16_t top = static_cast<int16_t>(device.height - toybox::kMargin - kPadHeight);
  if (wide(device)) {
    const fui::Rect board = boardRect(device);
    const int16_t left = static_cast<int16_t>(board.right() + toybox::kFrame + toybox::kGutter * 2);
    cx = static_cast<int16_t>(left + (device.width - toybox::kMargin - left) / 2);
  }
  const int16_t centreX = static_cast<int16_t>(cx - kPadButtonW / 2);
  const int16_t sideOffset = static_cast<int16_t>(kPadButtonW / 2 + kPadGap);
  switch (direction) {
    case game2048::Direction::Up:
      return fui::makeRect(centreX, top, kPadButtonW, kPadButtonH);
    case game2048::Direction::Down:
      return fui::makeRect(centreX, static_cast<int16_t>(top + (kPadButtonH + kPadGap) * 2), kPadButtonW,
                           kPadButtonH);
    case game2048::Direction::Left:
      return fui::makeRect(static_cast<int16_t>(cx - sideOffset - kPadButtonW),
                           static_cast<int16_t>(top + kPadButtonH + kPadGap), kPadButtonW, kPadButtonH);
    case game2048::Direction::Right:
      return fui::makeRect(static_cast<int16_t>(cx + sideOffset), static_cast<int16_t>(top + kPadButtonH + kPadGap),
                           kPadButtonW, kPadButtonH);
  }
  return fui::makeRect(centreX, top, kPadButtonW, kPadButtonH);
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
    case View::Confirm:
      buildConfirm(screen);
      return;
    case View::Board:
      buildBoard(screen, model);
      return;
    case View::Result:
      buildResult(screen, model);
      return;
  }
}

}  // namespace g2048ui
