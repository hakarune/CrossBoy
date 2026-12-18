#include "HangmanScreens.h"

#include <cstdio>

#include "../ui/ToyboxFormat.h"

namespace hmui {

namespace {

namespace hm = hangman;

// The header band with the offset rule under it, as the other toybox apps wear
// it. A local copy rather than a shared helper, for the reason LinkScreens
// gives: a copy is cheaper than a header dependency between apps.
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

// --- the keyboard ----------------------------------------------------------
//
// Rows of 7, 7, 7 and 5. Square 60px keys, which is a full thumb: a 26-key grid
// on a 480px panel is the one place in this app where the target size is the
// whole design problem, and four rows of seven is what makes them square rather
// than letterboxes.
//
// The last row of five is CENTRED. Left-aligned it reads as a row that ran out,
// and the two gaps either side are what say the alphabet ended.
constexpr int16_t kKeySize = 60;
constexpr int16_t kKeyGap = 4;
constexpr int16_t kRowGap = 6;
constexpr int kKeysPerRow = 7;
constexpr int kKeyRows = 4;

constexpr int16_t kKeyboardWidth = kKeysPerRow * kKeySize + (kKeysPerRow - 1) * kKeyGap;
constexpr int16_t kKeyboardHeight = kKeyRows * kKeySize + (kKeyRows - 1) * kRowGap;

// How many keys are on `row`, and the first key's index. Derived from the row
// width rather than tabulated, so a change to kKeysPerRow cannot leave a table
// disagreeing with the loop that draws from it.
constexpr int keysOnRow(const int row) {
  const int first = row * kKeysPerRow;
  const int left = kKeys - first;
  return left < kKeysPerRow ? left : kKeysPerRow;
}

int16_t keyboardLeft(const fui::DeviceContext& device) {
  return static_cast<int16_t>((device.width - kKeyboardWidth) / 2);
}

int16_t keyboardTop(const fui::DeviceContext& device) {
  return static_cast<int16_t>(device.height - toybox::kMargin - kKeyboardHeight);
}

// The gallows and the word live between the chrome and the keyboard.
int16_t playTop() { return static_cast<int16_t>(toybox::kChromeHeight + toybox::kGutter * 2); }

// --- the gallows -----------------------------------------------------------
//
// The frame -- post, base, beam and rope -- is drawn from the FIRST paint,
// before any mistake. That is what hangman looks like, and it also means the
// area has a shape to read at zero wrong guesses instead of being blank until
// you get something wrong.
//
// The twelve STAGES are the figure: head, body, two arms, two legs, then two
// hands, two feet and two eyes. Twelve parts for twelve lives, and the count
// comes from hm::kMaxWrong rather than from a literal here, so a stage nobody
// can reach and a last one that ends the game a guess early are both impossible
// rather than merely unlikely.
constexpr int16_t kStroke = 6;

void drawGallows(toybox::Screen& screen, const fui::Rect& area, const int wrong) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const auto bar = [&](const int16_t x, const int16_t y, const int16_t w, const int16_t h) {
    screen.target().fill(fui::makeRect(x, y, w, h), ink);
  };
  // A square brush stepped along a run, for the limbs. A fill-only target has
  // no line primitive, and the brush is what gives a diagonal its weight.
  const auto line = [&](const int16_t x0, const int16_t y0, const int16_t x1, const int16_t y1) {
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    const int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    const int steps = dx > dy ? dx : dy;
    for (int step = 0; step <= steps; ++step) {
      const int16_t x = static_cast<int16_t>(x0 + (x1 - x0) * step / (steps == 0 ? 1 : steps));
      const int16_t y = static_cast<int16_t>(y0 + (y1 - y0) * step / (steps == 0 ? 1 : steps));
      bar(static_cast<int16_t>(x - kStroke / 2), static_cast<int16_t>(y - kStroke / 2), kStroke, kStroke);
    }
  };

  // The frame. The post stands on the left of the area and the beam reaches
  // right, so the figure hangs in the middle of it.
  const int16_t baseY = static_cast<int16_t>(area.y + area.height - kStroke);
  const int16_t postX = static_cast<int16_t>(area.x + area.width / 4);
  const int16_t beamY = area.y;
  const int16_t ropeX = static_cast<int16_t>(area.x + area.width * 3 / 4);
  constexpr int16_t kRopeLength = 34;

  bar(static_cast<int16_t>(postX - area.width / 8), baseY, static_cast<int16_t>(area.width / 2), kStroke);
  bar(postX, beamY, kStroke, static_cast<int16_t>(baseY - beamY));
  bar(postX, beamY, static_cast<int16_t>(ropeX - postX + kStroke), kStroke);
  bar(ropeX, beamY, kStroke, kRopeLength);

  // The figure, hanging from the rope.
  const int16_t headR = 26;
  const int16_t headCx = static_cast<int16_t>(ropeX + kStroke / 2);
  const int16_t headCy = static_cast<int16_t>(beamY + kRopeLength + headR);
  const int16_t bodyTop = static_cast<int16_t>(headCy + headR);
  const int16_t bodyLength = 78;
  const int16_t bodyBottom = static_cast<int16_t>(bodyTop + bodyLength);
  const int16_t limb = 42;

  // One switch-free ladder: each stage is drawn when `wrong` has reached it, so
  // stage N always implies stages 1..N-1 and there is no state to get wrong.
  if (wrong >= 1) toybox::ring(screen, headCx, headCy, headR, kStroke, fui::Color::Black, fui::Color::White);
  if (wrong >= 2) bar(static_cast<int16_t>(headCx - kStroke / 2), bodyTop, kStroke, bodyLength);
  if (wrong >= 3) {
    line(headCx, static_cast<int16_t>(bodyTop + 18), static_cast<int16_t>(headCx - limb),
         static_cast<int16_t>(bodyTop + 18 + limb / 2));
  }
  if (wrong >= 4) {
    line(headCx, static_cast<int16_t>(bodyTop + 18), static_cast<int16_t>(headCx + limb),
         static_cast<int16_t>(bodyTop + 18 + limb / 2));
  }
  if (wrong >= 5) {
    line(headCx, bodyBottom, static_cast<int16_t>(headCx - limb), static_cast<int16_t>(bodyBottom + limb));
  }
  if (wrong >= 6) {
    line(headCx, bodyBottom, static_cast<int16_t>(headCx + limb), static_cast<int16_t>(bodyBottom + limb));
  }
  // Hands: a round blob at the end of each arm.
  constexpr int16_t kHandR = 8;
  const int16_t handY = static_cast<int16_t>(bodyTop + 18 + limb / 2);
  if (wrong >= 7) toybox::disc(screen, static_cast<int16_t>(headCx - limb), handY, kHandR, fui::Color::Black);
  if (wrong >= 8) toybox::disc(screen, static_cast<int16_t>(headCx + limb), handY, kHandR, fui::Color::Black);
  // Feet: a short bar pointing outward from the end of each leg.
  constexpr int16_t kFootLength = 18;
  const int16_t footY = static_cast<int16_t>(bodyBottom + limb - kStroke / 2);
  if (wrong >= 9) {
    bar(static_cast<int16_t>(headCx - limb - kFootLength), footY, static_cast<int16_t>(kFootLength + kStroke / 2),
        kStroke);
  }
  if (wrong >= 10) {
    bar(static_cast<int16_t>(headCx + limb - kStroke / 2), footY, static_cast<int16_t>(kFootLength + kStroke / 2),
        kStroke);
  }
  // Eyes last: two dots in the face.
  constexpr int16_t kEyeR = 4;
  const int16_t eyeY = static_cast<int16_t>(headCy - 4);
  if (wrong >= 11) toybox::disc(screen, static_cast<int16_t>(headCx - 9), eyeY, kEyeR, fui::Color::Black);
  if (wrong >= 12) toybox::disc(screen, static_cast<int16_t>(headCx + 9), eyeY, kEyeR, fui::Color::Black);
}

// The word as slots: a rule under each letter, with the revealed letters sitting
// on them. Slot width shrinks to fit the longest word rather than being fixed,
// because an eighteen-letter word at a six-letter word's size runs off the
// panel and the renderer would simply clip it.
void drawWord(toybox::Screen& screen, const fui::Rect& area, const hm::Game& game) {
  const int length = static_cast<int>(game.length);
  if (length <= 0) return;

  constexpr int16_t kMaxSlot = 44;
  constexpr int16_t kSlotGap = 6;
  int16_t slot = static_cast<int16_t>((area.width - (length - 1) * kSlotGap) / length);
  if (slot > kMaxSlot) slot = kMaxSlot;
  if (slot < 8) slot = 8;
  const int16_t width = static_cast<int16_t>(length * slot + (length - 1) * kSlotGap);
  const int16_t left = static_cast<int16_t>(area.x + (area.width - width) / 2);

  fui::TextStyle letter;
  letter.font = toybox::kBodyFont;
  letter.align = fui::TextAlign::Center;

  const int16_t ruleY = static_cast<int16_t>(area.y + area.height - toybox::kRule);
  for (int i = 0; i < length; ++i) {
    const int16_t x = static_cast<int16_t>(left + i * (slot + kSlotGap));
    screen.target().fill(fui::makeRect(x, ruleY, slot, toybox::kRule), fui::Paint::solid(fui::Color::Black));
    if (!hm::revealed(game, i)) continue;
    char text[2] = {game.word[i], '\0'};
    screen.target().text(fui::makeRect(x, area.y, slot, static_cast<int16_t>(area.height - toybox::kRule - 4)), text,
                         letter);
  }
}

}  // namespace

fui::Rect keyboardRect(const fui::DeviceContext& device) {
  return fui::makeRect(keyboardLeft(device), keyboardTop(device), kKeyboardWidth, kKeyboardHeight);
}

fui::Rect keyRect(const fui::DeviceContext& device, const int index) {
  if (index < 0 || index >= kKeys) return fui::makeRect(0, 0, 0, 0);
  const int row = index / kKeysPerRow;
  const int column = index % kKeysPerRow;
  const int onRow = keysOnRow(row);
  // A short row is centred within the keyboard's width, which is what says the
  // alphabet ended rather than that the row ran out.
  const int16_t rowWidth = static_cast<int16_t>(onRow * kKeySize + (onRow - 1) * kKeyGap);
  const int16_t rowLeft = static_cast<int16_t>(keyboardLeft(device) + (kKeyboardWidth - rowWidth) / 2);
  return fui::makeRect(static_cast<int16_t>(rowLeft + column * (kKeySize + kKeyGap)),
                       static_cast<int16_t>(keyboardTop(device) + row * (kKeySize + kRowGap)), kKeySize, kKeySize);
}

int keyAt(const fui::DeviceContext& device, const int x, const int y) {
  // The inverse of keyRect, and written as a search over it rather than as
  // second arithmetic. Twenty-six rect tests per tap is nothing next to a panel
  // repaint, and it makes the two provably the same geometry: there is no
  // division or centring here that could round differently from the drawing.
  //
  // The gap between keys is DEAD on purpose. Growing each key by half a gap
  // would make a tap on the hairline between D and E land on one of them with
  // nothing on screen saying which, and a wrong letter costs a life.
  for (int index = 0; index < kKeys; ++index) {
    const fui::Rect box = keyRect(device, index);
    if (x >= box.x && x < box.x + box.width && y >= box.y && y < box.y + box.height) return index;
  }
  return -1;
}

int howToPages() { return 2; }

void buildCategories(toybox::Screen& screen, const CategoriesModel& model) {
  toyboxChrome(screen, "HANGMAN");

  char line[64];
  if (hm::played(model.record) > 0) {
    std::snprintf(line, sizeof(line), "%d PLAYED   %d GOT", hm::played(model.record), model.record.won);
  } else if (model.fallback) {
    // Said out loud, because the alternative is a player who put a file on the
    // card wondering whether it was read. PLAN.md asks for the fallback; this
    // is the fallback admitting it happened.
    std::snprintf(line, sizeof(line), "NO WORD LISTS ON THE CARD");
  } else {
    std::snprintf(line, sizeof(line), "PICK A CATEGORY");
  }
  const fui::Rect head = screen.takeTop(26);
  fui::TextStyle small;
  small.font = toybox::kTileFont;
  small.align = fui::TextAlign::Left;
  screen.target().text(head, line, small);
  screen.target().fill(fui::makeRect(head.x, static_cast<int16_t>(head.bottom() + 6), head.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  // One row per category, then HOW TO PLAY. The how-to is a row of this list
  // rather than a screen of its own above it, so the front door is the picker
  // and playing stays one tap from here.
  fui::ListItem rows[hm::kMaxCategories + 1] = {};
  // The word counts the rows point at. Function-local rather than static: a
  // ListItem holds a `const char*`, so the storage only has to outlive the
  // screen.list() call below, and a static would make this builder unsafe to
  // call twice.
  char counts[hm::kMaxCategories][16] = {};
  int count = 0;
  for (int i = 0; i < model.count && count < hm::kMaxCategories; ++i) {
    rows[count].label = model.rows[i].name;
    // The word count, because a category of four words and one of ninety play
    // very differently and nothing else on this screen would say so.
    std::snprintf(counts[count], sizeof(counts[count]), "%d", model.rows[i].words);
    rows[count].value = counts[count];
    rows[count].actionValue = static_cast<int16_t>(i);
    ++count;
  }
  // HOW TO PLAY carries -1, which is the one value no category index can take,
  // so the activity routes on the value rather than on a row number it would
  // have to keep in step with the list's length.
  rows[count].label = "HOW TO PLAY";
  rows[count].actionValue = static_cast<int16_t>(-1);
  ++count;

  const int selected = model.selected < 0 ? 0 : model.selected;
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = static_cast<int16_t>(selected);
  list.action = ActionCategoryRow;
  screen.list(list, 0, fui::LayoutAnchor::Top);
}

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  const int page = model.page < 0 ? 0 : (model.page >= howToPages() ? howToPages() - 1 : model.page);

  char progress[toybox::kSlashCounterChars];
  std::snprintf(progress, sizeof(progress), "%d/%d", page + 1, howToPages());
  toyboxChrome(screen, "HOW TO PLAY", progress);

  fui::ButtonProps next;
  next.label = page + 1 < howToPages() ? "NEXT" : "GOT IT";
  next.action = ActionHowToNext;
  screen.button(next, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  static const char* const kLines[] = {
      "TAP A LETTER. IF IT IS IN THE WORD IT FILLS IN EVERY PLACE IT APPEARS.",
      "A LETTER THAT IS NOT IN THE WORD COSTS A LIFE. TWELVE WRONG AND THE GAME ENDS.",
  };
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 3;
  screen.target().text(fui::makeRect(area.x, area.y, area.width, 120), kLines[page], body);

  // The real drawing at the real size, so the picture cannot teach a gallows
  // the game does not draw. Page 0 shows the frame with no mistakes on it;
  // page 1 shows it complete, which is what twelve lives spent looks like.
  const fui::Rect gallows =
      fui::makeRect(static_cast<int16_t>(area.x + area.width / 6), static_cast<int16_t>(area.y + 150),
                    static_cast<int16_t>(area.width * 2 / 3), 240);
  drawGallows(screen, gallows, page == 0 ? 0 : hm::kMaxWrong);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  // The lives live in the band's right label, so they cost no body space on the
  // one screen that has none to spare.
  char lives[toybox::kOfCounterChars];
  std::snprintf(lives, sizeof(lives), "%d LEFT", hm::livesLeft(model.game));
  fui::HeaderProps header;
  header.title = model.category != nullptr ? model.category : "HANGMAN";
  header.rightLabel = lives;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);

  const fui::DeviceContext device = screen.device();
  const fui::Rect keyboard = keyboardRect(device);

  // The three bands between the chrome and the keyboard, measured from both
  // ends rather than stacked from the top: the keyboard is pinned to the foot
  // and the gallows to the chrome, which keeps the slack in one place.
  constexpr int16_t kWordBand = 66;
  constexpr int16_t kMissBand = 30;
  const int16_t missTop = static_cast<int16_t>(keyboard.y - toybox::kGutter - kMissBand);
  const int16_t wordTop = static_cast<int16_t>(missTop - toybox::kGutter - kWordBand);
  const int16_t gallowsBottom = static_cast<int16_t>(wordTop - toybox::kGutter);

  const fui::Rect gallows =
      fui::makeRect(static_cast<int16_t>(toybox::kMargin + device.width / 8), playTop(),
                    static_cast<int16_t>(device.width * 2 / 3), static_cast<int16_t>(gallowsBottom - playTop()));
  drawGallows(screen, gallows, static_cast<int>(model.game.wrong));

  drawWord(screen,
           fui::makeRect(toybox::kMargin, wordTop, static_cast<int16_t>(device.width - toybox::kMargin * 2), kWordBand),
           model.game);

  // The letters already spent, so a player can see what they have tried
  // without reading the keyboard's disabled keys one by one.
  char wrong[hm::kAlphabet + 1];
  if (hm::wrongLetters(model.game, wrong) > 0) {
    fui::TextStyle style;
    style.font = toybox::kTileFont;
    style.align = fui::TextAlign::Center;
    screen.target().text(
        fui::makeRect(toybox::kMargin, missTop, static_cast<int16_t>(device.width - toybox::kMargin * 2), kMissBand),
        wrong, style);
  }

  // The keyboard. A key already asked for is DITHERED and keeps its place and
  // its letter: dither is this fork's disabled treatment, and a key that
  // vanished would take its space with it and move every key after it under a
  // thumb that knew where they were.
  fui::TextStyle keyText;
  keyText.font = toybox::kBodyFont;
  keyText.align = fui::TextAlign::Center;
  fui::TextStyle spentText = keyText;

  for (int index = 0; index < kKeys; ++index) {
    const char letter = static_cast<char>('A' + index);
    const fui::Rect box = keyRect(device, index);
    const bool spent = hm::asked(model.game, letter);
    if (spent) {
      screen.target().fill(box, fui::Paint::dither(fui::Color::LightGray));
    }
    screen.target().stroke(box, fui::Paint::solid(fui::Color::Black), toybox::kHairline * 2);
    char text[2] = {letter, '\0'};
    // Centred on the key's cap height the way the rest of the fork does, by
    // handing the component a box inset to the ink rather than the whole key.
    screen.target().text(fui::makeRect(box.x, static_cast<int16_t>(box.y + 14), box.width, 32), text,
                         spent ? spentText : keyText);
  }
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  char record[48];
  std::snprintf(record, sizeof(record), "%d OF %d", model.record.won, hm::played(model.record));
  fui::HeaderProps header;
  header.title = hm::headline(model.outcome);
  header.rightLabel = record;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  screen.button(done, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  screen.button(again, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();

  // THE WORD, large and spelled out, whether it was got or not. On a loss this
  // is the one thing the player wants and the thing PLAN.md asks for by name;
  // on a win it is the thing they just earned, so there is no reason to show it
  // only in defeat.
  fui::TextStyle word;
  word.font = toybox::kBodyFont;
  word.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(area.x, area.y, area.width, 60), model.game.word, word);

  if (model.category != nullptr) {
    fui::TextStyle caption;
    caption.font = toybox::kTileFont;
    caption.align = fui::TextAlign::Center;
    screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 64), area.width, 24), model.category,
                         caption);
  }

  // The gallows as it ended, which says how close it was without a number.
  const fui::Rect gallows =
      fui::makeRect(static_cast<int16_t>(area.x + area.width / 6), static_cast<int16_t>(area.y + 104),
                    static_cast<int16_t>(area.width * 2 / 3), 240);
  drawGallows(screen, gallows, static_cast<int>(model.game.wrong));
}

}  // namespace hmui
