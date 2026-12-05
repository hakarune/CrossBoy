#include "TicTacToeScreens.h"

#include <cstdio>

#include "../ui/ToyboxFormat.h"

namespace tttui {

namespace {

namespace ttt = tictactoe;

// The header band with the offset rule under it, as Connect Four and jaipur
// wear it. A local copy rather than a shared helper, for the reason
// LinkScreens gives: a copy is cheaper than a header dependency between apps.
void toyboxChrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  // rightLabel is drawn with subtitleText, and the theme's default is black on
  // the black band. Jaipur paid for this discovery; see its toyboxChrome.
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

// 144px, so three cells span 432 of the 480 panel and leave 24 either side.
// Chosen big rather than packed: nine cells is the fewest of any board in this
// fork, so the room goes into the target. A 144px square is over twice a
// thumb, which makes this the most forgiving board on the device.
constexpr int16_t kCell = 144;
constexpr int16_t kGridSide = kCell * ttt::kSide;

// The lines between cells. Drawn ON the boundaries rather than inside a cell,
// so every cell is the same size and the rect a tap is registered from is the
// rect the eye sees.
constexpr int16_t kGridLine = 6;

// The glyph's box inside its cell. 28px of clearance on every side, which is
// what keeps the mark clear of the grid lines and of the strike through a
// finished line.
constexpr int16_t kGlyphInset = 28;
constexpr int16_t kGlyphBox = kCell - kGlyphInset * 2;
// The nought, as a ring. Radius from the glyph box, weight heavy enough to
// read at 220ppi against the 6px grid lines.
constexpr int16_t kRingRadius = kGlyphBox / 2;
constexpr int16_t kRingWeight = 11;
// The cross's stroke. Matched to the ring's weight so neither mark reads as
// the bolder player.
constexpr int16_t kCrossWeight = 11;
// The strike through a finished line. Heavier than a glyph stroke, because it
// is the one mark that has to be seen before the board is read.
constexpr int16_t kStrikeWeight = 13;

int16_t gridLeft(const fui::DeviceContext& device) { return static_cast<int16_t>((device.width - kGridSide) / 2); }

// Where the BOARD screen's grid starts, as a pure function of the device.
//
// ANCHORED under the chrome rather than centred in what is left. The design
// language calls a block with equal slack above and below unresolved, and
// Connect Four reached the same answer: anchor the board, pin the furniture
// above the capsule, and leave the slack in one place between them.
int16_t boardGridTop(const fui::DeviceContext& device) {
  (void)device;
  return static_cast<int16_t>(toybox::kChromeHeight + toybox::kGutter * 2 + toybox::kBoardFrame);
}

// A line as a square brush stepped along its run.
//
// A fill-only target has no line primitive. The brush is what gives a diagonal
// its weight: a single-pixel trace is about a third as heavy as the same line
// drawn horizontally, which on this board would make the two diagonal wins look
// fainter than the six straight ones.
void strokeLine(toybox::Screen& screen, const int16_t x0, const int16_t y0, const int16_t x1, const int16_t y1,
                const int16_t weight, const fui::Paint& ink) {
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  const int dy = y1 > y0 ? y1 - y0 : y0 - y1;
  const int steps = dx > dy ? dx : dy;
  for (int step = 0; step <= steps; ++step) {
    const int16_t x = static_cast<int16_t>(x0 + (x1 - x0) * step / (steps == 0 ? 1 : steps));
    const int16_t y = static_cast<int16_t>(y0 + (y1 - y0) * step / (steps == 0 ? 1 : steps));
    screen.target().fill(
        fui::makeRect(static_cast<int16_t>(x - weight / 2), static_cast<int16_t>(y - weight / 2), weight, weight), ink);
  }
}

// The two marks, drawn into a cell rect.
//
// A ring and two crossed strokes, not two bitmaps. At this size a glyph is four
// lines of arithmetic and scales with the cell, and the pair that matters here
// is that both marks are built from the same stroke weight: a nought blitted
// from an asset and a cross drawn by hand is how one player's mark ends up
// visibly bolder than the other's.
void drawNought(toybox::Screen& screen, const fui::Rect& cell) {
  const int16_t cx = static_cast<int16_t>(cell.x + cell.width / 2);
  const int16_t cy = static_cast<int16_t>(cell.y + cell.height / 2);
  // Ink then paper: a ring is a disc with a smaller disc knocked out of it,
  // which closes by construction. Knocking out in PAPER rather than leaving it
  // hollow is the rule a light shape needs here, because a strike may already
  // have been drawn under this cell.
  toybox::ring(screen, cx, cy, kRingRadius, kRingWeight, fui::Color::Black, fui::Color::White);
}

void drawCross(toybox::Screen& screen, const fui::Rect& cell) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int16_t left = static_cast<int16_t>(cell.x + kGlyphInset);
  const int16_t top = static_cast<int16_t>(cell.y + kGlyphInset);
  const int16_t right = static_cast<int16_t>(left + kGlyphBox);
  const int16_t bottom = static_cast<int16_t>(top + kGlyphBox);
  strokeLine(screen, left, top, right, bottom, kCrossWeight, ink);
  strokeLine(screen, right, top, left, bottom, kCrossWeight, ink);
}

void drawMark(toybox::Screen& screen, const fui::Rect& cell, const uint8_t mark) {
  if (mark == ttt::kCross) drawCross(screen, cell);
  if (mark == ttt::kNought) drawNought(screen, cell);
}

// The grid, its frame and the marks in it. Shared by the board and the result
// screen so a position cannot be drawn two different ways.
//
// `markLine` is the three flat indices of a finished line, or null. Drawn
// BEFORE the marks, so the strike passes behind them: an O's paper fill
// interrupts it and an X sits on it, which is what a pencil through three marks
// already written looks like. Drawn over them it would swallow the thing it is
// pointing at, which is the defect Connect Four's bracket attempt recorded.
void drawGrid(toybox::Screen& screen, const int16_t top, const ttt::Game& game, const int* markLine) {
  const fui::DeviceContext device = screen.device();
  const int16_t left = gridLeft(device);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);

  // Paper first. The board is WHITE, not dithered, and that is a deliberate
  // break from the disc games next door: Connect Four dithers its slab so the
  // holes punched in it read as holes, and there are no holes here. Tic-tac-toe
  // is line art on paper, and a dithered ground behind an 11px stroke fights
  // it. It is also the cheap choice on e-ink, which matters because this is the
  // part of the screen that repaints every move.
  screen.target().fill(fui::makeRect(left, top, kGridSide, kGridSide), fui::Paint::solid(fui::Color::White));

  // The frame, heavier than anything inside it, so the board reads as one
  // object rather than as a grid that happens to have a line round it.
  screen.target().stroke(
      fui::makeRect(static_cast<int16_t>(left - toybox::kBoardFrame), static_cast<int16_t>(top - toybox::kBoardFrame),
                    static_cast<int16_t>(kGridSide + toybox::kBoardFrame * 2),
                    static_cast<int16_t>(kGridSide + toybox::kBoardFrame * 2)),
      ink, toybox::kBoardFrame);

  // The two interior lines each way, centred on the cell boundaries.
  for (int i = 1; i < ttt::kSide; ++i) {
    const int16_t at = static_cast<int16_t>(i * kCell - kGridLine / 2);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(left + at), top, kGridLine, kGridSide), ink);
    screen.target().fill(fui::makeRect(left, static_cast<int16_t>(top + at), kGridSide, kGridLine), ink);
  }

  if (markLine != nullptr && markLine[0] >= 0 && markLine[ttt::kLine - 1] >= 0) {
    const int first = markLine[0];
    const int last = markLine[ttt::kLine - 1];
    const int16_t x0 = static_cast<int16_t>(left + (first % ttt::kSide) * kCell + kCell / 2);
    const int16_t y0 = static_cast<int16_t>(top + (first / ttt::kSide) * kCell + kCell / 2);
    const int16_t x1 = static_cast<int16_t>(left + (last % ttt::kSide) * kCell + kCell / 2);
    const int16_t y1 = static_cast<int16_t>(top + (last / ttt::kSide) * kCell + kCell / 2);
    strokeLine(screen, x0, y0, x1, y1, kStrikeWeight, ink);
  }

  for (int cell = 0; cell < ttt::kCells; ++cell) {
    if (game.cell[cell] == ttt::kEmpty) continue;
    drawMark(screen, cellRect(device, cell), game.cell[cell]);
  }

  // The last mark played, ringed faintly at its corner. Nine cells of two
  // glyphs do not say what just changed, and "what did they play" is the first
  // thing a player asks on their turn.
  //
  // Suppressed once the game is settled, a draw included: nothing is going to
  // change again, so "what just changed" has nothing left to say. A dot in the
  // cell's top-left corner rather than over the mark, because the mark is line
  // art with paper inside it and a dot on top of an X is just a thicker X.
  if (markLine == nullptr && game.lastCell != ttt::kNoCell) {
    const fui::Rect where = cellRect(device, game.lastCell);
    toybox::disc(screen, static_cast<int16_t>(where.x + kGlyphInset / 2),
                 static_cast<int16_t>(where.y + kGlyphInset / 2), 7, fui::Color::Black);
  }
}

// The session record, as one line pinned above the capsule.
//
// Counted per MARK, which is the one reading true in both modes, and LABELLED
// per mode, because "YOU" is a lie when two people are passing the device
// across. The band carries a rule above it so it reads as furniture rather than
// as something on the board.
void tallyBand(toybox::Screen& screen, const fui::Rect& band, const ttt::Mode mode, const ttt::Tally& tally) {
  if (ttt::played(tally) == 0) return;

  char line[64];
  if (mode == ttt::Mode::PassAndPlay) {
    std::snprintf(line, sizeof(line), "X %d    O %d    DRAWN %d", tally.crossWins, tally.noughtWins, tally.draws);
  } else {
    // The player is X and the device is O (TicTacToeFlow's kPlayerMark), so the
    // two columns are named rather than spelled X and O.
    const int yours = ttt::kPlayerMark == ttt::kCross ? tally.crossWins : tally.noughtWins;
    const int theirs = ttt::kPlayerMark == ttt::kCross ? tally.noughtWins : tally.crossWins;
    std::snprintf(line, sizeof(line), "YOU %d    DEVICE %d    DRAWN %d", yours, theirs, tally.draws);
  }

  screen.target().fill(fui::makeRect(band.x, band.y, band.width, toybox::kRule), fui::Paint::solid(fui::Color::Black));
  fui::TextStyle style;
  style.font = toybox::kTileFont;
  style.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(band.x, static_cast<int16_t>(band.y + toybox::kRule + 10), band.width, 26), line,
                       style);
}

const char* difficultyLabel(const ttt::Difficulty difficulty) {
  return difficulty == ttt::Difficulty::Hard ? "HARD" : "EASY";
}

// A board at an arbitrary cell size, for the front door's ornament: frame,
// lines, marks, and the strike through the three that ended it.
void miniBoard(toybox::Screen& screen, const int16_t left, const int16_t top, const int16_t cell, const uint8_t* cells,
               const int* line) {
  const int16_t side = static_cast<int16_t>(cell * ttt::kSide);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  screen.target().fill(fui::makeRect(left, top, side, side), fui::Paint::solid(fui::Color::White));
  screen.target().stroke(
      fui::makeRect(static_cast<int16_t>(left - toybox::kFrame), static_cast<int16_t>(top - toybox::kFrame),
                    static_cast<int16_t>(side + toybox::kFrame * 2), static_cast<int16_t>(side + toybox::kFrame * 2)),
      ink, toybox::kFrame);
  // The lines scale with the cell rather than staying 6px: at ornament size a
  // full-weight grid is most of the picture.
  const int16_t weight = static_cast<int16_t>(cell / 16 < 2 ? 2 : cell / 16);
  for (int i = 1; i < ttt::kSide; ++i) {
    const int16_t at = static_cast<int16_t>(i * cell - weight / 2);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(left + at), top, weight, side), ink);
    screen.target().fill(fui::makeRect(left, static_cast<int16_t>(top + at), side, weight), ink);
  }

  if (line != nullptr && line[0] >= 0) {
    const int16_t x0 = static_cast<int16_t>(left + (line[0] % ttt::kSide) * cell + cell / 2);
    const int16_t y0 = static_cast<int16_t>(top + (line[0] / ttt::kSide) * cell + cell / 2);
    const int16_t x1 = static_cast<int16_t>(left + (line[ttt::kLine - 1] % ttt::kSide) * cell + cell / 2);
    const int16_t y1 = static_cast<int16_t>(top + (line[ttt::kLine - 1] / ttt::kSide) * cell + cell / 2);
    strokeLine(screen, x0, y0, x1, y1, static_cast<int16_t>(weight * 2), ink);
  }

  // Marks scaled to the smaller cell, by the same ratios the full board uses.
  const int16_t inset = static_cast<int16_t>(cell * kGlyphInset / kCell);
  const int16_t box = static_cast<int16_t>(cell - inset * 2);
  const int16_t stroke = static_cast<int16_t>(cell * kCrossWeight / kCell < 2 ? 2 : cell * kCrossWeight / kCell);
  for (int i = 0; i < ttt::kCells; ++i) {
    if (cells[i] == ttt::kEmpty) continue;
    const int16_t cx = static_cast<int16_t>(left + (i % ttt::kSide) * cell + cell / 2);
    const int16_t cy = static_cast<int16_t>(top + (i / ttt::kSide) * cell + cell / 2);
    if (cells[i] == ttt::kNought) {
      toybox::ring(screen, cx, cy, static_cast<int16_t>(box / 2), stroke, fui::Color::Black, fui::Color::White);
      continue;
    }
    const int16_t half = static_cast<int16_t>(box / 2);
    strokeLine(screen, static_cast<int16_t>(cx - half), static_cast<int16_t>(cy - half),
               static_cast<int16_t>(cx + half), static_cast<int16_t>(cy + half), stroke, ink);
    strokeLine(screen, static_cast<int16_t>(cx + half), static_cast<int16_t>(cy - half),
               static_cast<int16_t>(cx - half), static_cast<int16_t>(cy + half), stroke, ink);
  }
}

}  // namespace

fui::Rect cellRect(const fui::DeviceContext& device, const int cell) {
  // Cell 0 is the top-left and the index runs in reading order, exactly as the
  // rules store it, so this is the whole mapping and there is no flip.
  const int row = cell / ttt::kSide;
  const int column = cell % ttt::kSide;
  return fui::makeRect(static_cast<int16_t>(gridLeft(device) + column * kCell),
                       static_cast<int16_t>(boardGridTop(device) + row * kCell), kCell, kCell);
}

fui::Rect gridRect(const fui::DeviceContext& device) {
  return fui::makeRect(gridLeft(device), boardGridTop(device), kGridSide, kGridSide);
}

int howToPages() { return 3; }

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  toyboxChrome(screen, "TIC TAC TOE");

  // The front door in the documented band order: record, rule, the last game's
  // board as the ornament, doors anchored bottom.
  char record[64];
  if (model.mode == ttt::Mode::PassAndPlay) {
    std::snprintf(record, sizeof(record), "2 PLAYERS   %d PLAYED", ttt::played(model.tally));
  } else {
    const int yours = ttt::kPlayerMark == ttt::kCross ? model.tally.crossWins : model.tally.noughtWins;
    std::snprintf(record, sizeof(record), "VS DEVICE   %d PLAYED   %d WON", ttt::played(model.tally), yours);
  }
  const fui::Rect line = screen.takeTop(26);
  fui::TextStyle small;
  small.font = toybox::kTileFont;
  small.align = fui::TextAlign::Left;
  screen.target().text(line, record, small);
  screen.target().fill(fui::makeRect(line.x, static_cast<int16_t>(line.bottom() + 6), line.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[static_cast<int>(MenuRow::Play)].label = "PLAY";
  rows[static_cast<int>(MenuRow::Play)].actionValue = static_cast<int16_t>(MenuRow::Play);
  // A value row rather than two rows of its own, so PLAY stays one tap and the
  // strength is readable without opening anything. Tapping it toggles, which is
  // why it is a list row and not Screen::settingRow(): settingRow does layout
  // only and skips the theming every other row here gets.
  rows[static_cast<int>(MenuRow::Difficulty)].label = "DIFFICULTY";
  rows[static_cast<int>(MenuRow::Difficulty)].value = difficultyLabel(model.difficulty);
  rows[static_cast<int>(MenuRow::Difficulty)].actionValue = static_cast<int16_t>(MenuRow::Difficulty);
  rows[static_cast<int>(MenuRow::TwoPlayers)].label = "2 PLAYERS";
  rows[static_cast<int>(MenuRow::TwoPlayers)].subtitle = "PASS AND PLAY";
  rows[static_cast<int>(MenuRow::TwoPlayers)].actionValue = static_cast<int16_t>(MenuRow::TwoPlayers);
  rows[static_cast<int>(MenuRow::HowTo)].label = "HOW TO PLAY";
  rows[static_cast<int>(MenuRow::HowTo)].actionValue = static_cast<int16_t>(MenuRow::HowTo);

  // Row 0 reads selected by default, jaipur's own trick: the most likely tap is
  // also the loudest thing below the rule.
  const int selected = model.selected < 0 ? 0 : model.selected;
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = static_cast<int16_t>(selected);
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const fui::Rect listBand =
      fui::makeRect(content.x, static_cast<int16_t>(content.bottom() - listHeight), content.width, listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);

  if (!model.hasHistory || model.lastCells == nullptr) return;

  // The last game, held where the eye rests: the final board with the three
  // that ended it still struck through. Ornament made of the app's own material
  // and the app's own data, the only kind this fork allows.
  constexpr int16_t kMini = 56;
  const int16_t slabSide = static_cast<int16_t>(kMini * ttt::kSide);
  const int16_t areaTop = static_cast<int16_t>(line.bottom() + 6 + toybox::kRule);
  const int16_t room = static_cast<int16_t>(listBand.y - areaTop);
  const int16_t blockH = static_cast<int16_t>(slabSide + 14 + 24);
  const int16_t top = static_cast<int16_t>(areaTop + (room > blockH ? (room - blockH) / 2 : 12));
  const fui::DeviceContext device = screen.device();
  miniBoard(screen, static_cast<int16_t>((device.width - slabSide) / 2), top, kMini, model.lastCells, model.lastLine);

  const char* caption = "LAST GAME: A DRAW";
  if (model.lastLine != nullptr && model.lastLine[0] >= 0) {
    // Which mark won is readable from the board itself, so the caption says
    // what it meant for the person reading it.
    const uint8_t winner = model.lastCells[model.lastLine[0]];
    if (model.mode == ttt::Mode::PassAndPlay) {
      caption = winner == ttt::kCross ? "LAST GAME: X WON" : "LAST GAME: O WON";
    } else {
      caption = winner == ttt::kPlayerMark ? "LAST GAME: YOU WON" : "LAST GAME: THE DEVICE WON";
    }
  }
  fui::TextStyle cap;
  cap.font = toybox::kTileFont;
  cap.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(content.x, static_cast<int16_t>(top + slabSide + 14), content.width, 24), caption,
                       cap);
}

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  const int page = model.page < 0 ? 0 : (model.page >= howToPages() ? howToPages() - 1 : model.page);

  // The page counter lives in the black band, jaipur's way, so it costs no body
  // space.
  char progress[toybox::kOfCounterChars];
  std::snprintf(progress, sizeof(progress), "%d OF %d", page + 1, howToPages());
  toyboxChrome(screen, "HOW TO PLAY", progress);

  fui::ButtonProps next;
  next.label = page + 1 < howToPages() ? "NEXT" : "GOT IT";
  next.action = ActionHowToNext;
  screen.button(next, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();

  static const char* const kLines[] = {
      "TAP A SQUARE TO PUT YOUR MARK IN IT. YOU ARE X, AND X ALWAYS GOES FIRST.",
      "THREE IN A LINE WINS. ACROSS, DOWN, OR ON EITHER DIAGONAL LIKE THIS ONE.",
      "EASY PLAYS ANYWHERE. HARD CANNOT BE BEATEN, SO A DRAW AGAINST IT IS A WIN.",
  };
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 3;
  screen.target().text(fui::makeRect(area.x, area.y, area.width, 120), kLines[page], body);

  // A fragment of the real board at a size that fits beside the words: the same
  // drawing code, so the picture cannot teach a board the game does not draw.
  constexpr int16_t kFragment = 92;
  const int16_t side = static_cast<int16_t>(kFragment * ttt::kSide);
  const int16_t bandTop = static_cast<int16_t>(area.y + 150);
  int16_t top = static_cast<int16_t>(bandTop + (area.bottom() - bandTop - side) / 2);
  if (top < bandTop) top = bandTop;

  // Page 0: a board part-played, so "tap a square" has a picture of squares
  //         that are still free beside ones that are not.
  // Page 1: a DIAGONAL win with the strike on it, which is the line a new
  //         player misses and the one the result screen will draw.
  // Page 2: the same diagonal from the other corner, played out to a draw, so
  //         the page about strength shows the result it is talking about.
  static const uint8_t kBoards[3][ttt::kCells] = {
      {ttt::kCross, ttt::kEmpty, ttt::kEmpty, ttt::kEmpty, ttt::kNought, ttt::kEmpty, ttt::kEmpty, ttt::kEmpty,
       ttt::kEmpty},
      {ttt::kCross, ttt::kNought, ttt::kNought, ttt::kEmpty, ttt::kCross, ttt::kEmpty, ttt::kNought, ttt::kEmpty,
       ttt::kCross},
      {ttt::kCross, ttt::kNought, ttt::kCross, ttt::kCross, ttt::kNought, ttt::kNought, ttt::kNought, ttt::kCross,
       ttt::kCross},
  };
  static constexpr int kDiagonal[ttt::kLine] = {0, 4, 8};
  miniBoard(screen, static_cast<int16_t>((screen.device().width - side) / 2), top, kFragment, kBoards[page],
            page == 1 ? kDiagonal : nullptr);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  fui::HeaderProps header;
  header.title = "TIC TAC TOE";
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  // The capsule first, so the board can never grow into it.
  fui::ButtonProps status;
  if (model.mode == ttt::Mode::PassAndPlay) {
    status.label = model.game.turn == ttt::kCross ? "X TO PLAY" : "O TO PLAY";
  } else {
    status.label = model.awaitingTap ? "YOUR TURN" : "THINKING";
  }
  status.action = fui::NO_ACTION;
  status.borderEdges = fui::EdgesNone;
  screen.button(status, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  // Then the record, pinned above the capsule, so the slack ends up in one
  // place between two anchored blocks rather than split into two nothings.
  tallyBand(screen, screen.takeBottom(40, toybox::kGutter), model.mode, model.tally);

  const fui::DeviceContext device = screen.device();
  drawGrid(screen, boardGridTop(device), model.game, nullptr);

  // The cells, registered FROM the rects that drew them. Nine of twenty-four
  // slots, so the board gets a real hit table rather than a second piece of
  // arithmetic to disagree with the drawing.
  //
  // Only the open cells, and only while this screen is waiting for a tap. An
  // occupied cell is visibly occupied, and on the brain's turn the whole board
  // is not a target -- registering it anyway would take a tap, do nothing, and
  // repaint an identical screen, which is what a bug looks like.
  if (!model.awaitingTap) return;
  for (int cell = 0; cell < ttt::kCells; ++cell) {
    if ((model.open & (1u << cell)) == 0) continue;
    screen.frame().hit(cellRect(device, cell), ActionCell, static_cast<int16_t>(cell));
  }
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  fui::HeaderProps header;
  header.title = ttt::headline(model.outcome, model.mode);
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  // PLAY AGAIN over DONE, the pair every finished game in this fork offers, in
  // the same order and with the same words.
  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  screen.button(done, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  screen.button(again, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  tallyBand(screen, screen.takeBottom(40, toybox::kGutter), model.mode, model.tally);

  // The final board with the three that ended it struck through. Not a score:
  // tic-tac-toe has none, and the question at the end is which three.
  drawGrid(screen, boardGridTop(screen.device()), model.game,
           model.outcome == ttt::Outcome::Draw ? nullptr : model.line);
}

}  // namespace tttui
