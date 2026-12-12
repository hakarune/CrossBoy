#include "FlashScreens.h"

#include <cstdio>

#include "../ui/ToyboxFormat.h"
#include "../ui/ToyboxIcons.h"

namespace flashui {

namespace {

// The header band with a back chevron, as GameBoyScreens wears it. A local
// copy rather than a shared helper, for the reason LinkScreens gives: a copy
// is cheaper than a header dependency between apps.
void toyboxChrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  fui::StyleSet back;
  back.explicitlySet = true;
  back.normal.background = fui::Paint::solid(fui::Color::Black);
  back.normal.foreground = fui::Paint::solid(fui::Color::White);
  back.normal.border = fui::Paint::solid(fui::Color::White);
  back.normal.borderWidth = toybox::kHairline;
  back.selected = back.normal;
  back.focused = back.normal;
  back.active = back.normal;
  header.leadingIcon = fui::bitmapFromIcon(icon_wiki_back_32);
  header.leadingAction = ActionBack;
  header.leadingStyles = back;
  header.leadingRadius = toybox::kPillRadius / 2;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

fui::TextStyle style(const fui::FontId font, const fui::TextAlign align = fui::TextAlign::Left,
                     const uint8_t lines = 1) {
  fui::TextStyle text;
  text.font = font;
  text.align = align;
  text.maxLines = lines;
  return text;
}

void line(toybox::Screen& screen, const fui::Rect& at, const char* text, const fui::FontId font,
          const fui::TextAlign align = fui::TextAlign::Left, const uint8_t lines = 1) {
  screen.target().text(at, text, style(font, align, lines));
}

void rule(toybox::Screen& screen, const int16_t x, const int16_t y, const int16_t width) {
  screen.target().fill(fui::makeRect(x, y, width, toybox::kRule), fui::Paint::solid(fui::Color::Black));
}

void button(toybox::Screen& screen, const fui::Rect& at, const char* label, const fui::ActionId action,
            const int16_t value = 0, const bool enabled = true) {
  fui::ButtonProps props;
  props.label = label;
  props.action = action;
  props.value = value;
  props.enabled = enabled;
  screen.button(props, at);
}

// One face of a card, wrapped into `area` from line `scroll`. True when lines
// remain below the area.
bool face(toybox::Screen& screen, const fui::Rect& area, const char* text, const fui::FontId font, const int scroll) {
  fui::TextAreaProps props;
  props.text = text != nullptr ? text : "";
  props.style = style(font);
  props.showCaret = false;
  props.topLine = static_cast<uint32_t>(scroll < 0 ? 0 : scroll);
  fui::textArea(screen.frame(), area, props);
  const int16_t lineHeight = screen.target().lineHeight(font);
  if (lineHeight <= 0) return false;
  const uint32_t visible = static_cast<uint32_t>(area.height / lineHeight);
  const uint32_t lines = fui::textAreaMeasure(screen.target(), area.width, props.text, props.style, 0).lineCount;
  return lines > props.topLine + visible;
}

}  // namespace

void buildLibrary(toybox::Screen& screen, const LibraryModel& model) {
  char counter[toybox::kOfCounterChars] = "";
  if (model.pages > 1) std::snprintf(counter, sizeof(counter), "%d OF %d", model.page + 1, model.pages);
  toyboxChrome(screen, "FLASHCARDS", counter[0] != '\0' ? counter : nullptr);

  if (model.count == 0) {
    const fui::Rect area = screen.body();
    line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 200),
         "NO DECKS YET. PUT AN ANKI EXPORT (.APKG OR .COLPKG) OR A .CSV, .TSV OR .TXT FILE OF FRONT,BACK LINES IN "
         "/FLASHCARDS/ ON THE CARD, OR UPLOAD ONE FROM THE WEB PORTAL.",
         toybox::kBodyFont, fui::TextAlign::Center, 6);
    return;
  }

  char summary[48];
  if (model.truncated) {
    std::snprintf(summary, sizeof(summary), "%d DUE TODAY. SOME DECKS NOT SHOWN", model.dueToday);
  } else {
    std::snprintf(summary, sizeof(summary), "%d DUE TODAY", model.dueToday);
  }
  const fui::Rect head = screen.takeTop(26);
  line(screen, head, summary, toybox::kTileFont);
  rule(screen, head.x, static_cast<int16_t>(head.bottom() + 6), head.width);
  screen.takeTop(12);

  fui::ListItem items[kRowsPerPage] = {};
  int count = 0;
  for (int i = 0; i < model.count && count < kRowsPerPage; ++i) {
    items[count].label = model.rows[i].label;
    items[count].value = model.rows[i].value;
    items[count].actionValue = static_cast<int16_t>(i);
    ++count;
  }
  fui::ListProps list;
  list.items = items;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = -1;
  list.action = ActionRow;
  screen.list(list, 0, fui::LayoutAnchor::Top);
}

void buildDeck(toybox::Screen& screen, const DeckModel& model) {
  toyboxChrome(screen, model.title != nullptr ? model.title : "DECK");
  const fui::Rect area = screen.body();

  if (model.confirmDelete) {
    line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 120),
         "DELETE THIS DECK? ITS REVIEW HISTORY GOES WITH IT. THE FILE IT WAS IMPORTED FROM STAYS ON THE CARD.",
         toybox::kBodyFont, fui::TextAlign::Center, 4);
    button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "CANCEL", ActionCancel);
    button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "DELETE", ActionConfirm);
    return;
  }

  button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "DELETE DECK", ActionDelete);
  const bool canStudy = !model.clockUnset && !model.unreadable && model.due + model.fresh > 0;
  button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "START REVIEW", ActionStart, 0, canStudy);

  if (model.unreadable) {
    line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 120),
         "THIS DECK COULD NOT BE READ. DELETE IT AND IMPORT THE FILE AGAIN.", toybox::kBodyFont,
         fui::TextAlign::Center, 4);
    return;
  }

  // Three big numbers, the way Anki's deck overview reads.
  struct Figure {
    const char* label;
    int value;
  };
  const Figure figures[] = {{"DUE", model.due}, {"NEW", model.fresh}, {"CARDS", model.total}};
  const int16_t column = static_cast<int16_t>(area.width / 3);
  for (int i = 0; i < 3; ++i) {
    char number[12];
    std::snprintf(number, sizeof(number), "%d", figures[i].value);
    const int16_t x = static_cast<int16_t>(area.x + i * column);
    line(screen, fui::makeRect(x, static_cast<int16_t>(area.y + 30), column, 60), number, toybox::kDisplayFont,
         fui::TextAlign::Center);
    line(screen, fui::makeRect(x, static_cast<int16_t>(area.y + 96), column, 26), figures[i].label, toybox::kTileFont,
         fui::TextAlign::Center);
  }
  rule(screen, area.x, static_cast<int16_t>(area.y + 140), area.width);

  char status[96];
  if (model.clockUnset) {
    std::snprintf(status, sizeof(status), "THE CLOCK IS NOT SET. CONNECT TO WI-FI ONCE SO REVIEWS ARE DATED.");
  } else if (model.due + model.fresh == 0) {
    std::snprintf(status, sizeof(status), "ALL DONE FOR TODAY. %d REVIEWED.", model.reviewedToday);
  } else if (model.reviewedToday > 0) {
    std::snprintf(status, sizeof(status), "%d REVIEWED TODAY.", model.reviewedToday);
  } else {
    status[0] = '\0';
  }
  if (status[0] != '\0') {
    line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 160), area.width, 90), status,
         toybox::kBodyFont, fui::TextAlign::Center, 3);
  }
}

bool buildCard(toybox::Screen& screen, const CardModel& model) {
  char left[toybox::kOfCounterChars];
  std::snprintf(left, sizeof(left), "%d LEFT", model.remaining);
  toyboxChrome(screen, model.title != nullptr ? model.title : "FLASHCARDS", left);

  if (!model.revealed) {
    button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "SHOW ANSWER", ActionReveal);
    const fui::Rect area = screen.body();
    return face(screen, area, model.front, toybox::kBodyFont, model.scroll);
  }

  // Four ratings in a row, with the interval each would give over it.
  static constexpr const char* kLabels[4] = {"AGAIN", "HARD", "GOOD", "EASY"};
  const fui::Rect buttons = screen.takeBottom(toybox::kPillHeight, toybox::kGutter);
  const fui::Rect hints = screen.takeBottom(24, 4);
  constexpr int16_t kGap = 6;
  const int16_t width = static_cast<int16_t>((buttons.width - 3 * kGap) / 4);
  for (int i = 0; i < 4; ++i) {
    const int16_t x = static_cast<int16_t>(buttons.x + i * (width + kGap));
    button(screen, fui::makeRect(x, buttons.y, width, buttons.height), kLabels[i], ActionRate,
           static_cast<int16_t>(i + 1));
    if (model.intervals[i] != nullptr) {
      line(screen, fui::makeRect(x, hints.y, width, hints.height), model.intervals[i], toybox::kTileFont,
           fui::TextAlign::Center);
    }
  }

  // The question stays on screen, small, above the answer: the answer is
  // read against it.
  const fui::Rect area = screen.body();
  const int16_t questionLines = 3;
  const int16_t questionHeight =
      static_cast<int16_t>(screen.target().lineHeight(toybox::kTileFont) * questionLines);
  line(screen, fui::makeRect(area.x, area.y, area.width, questionHeight), model.front, toybox::kTileFont,
       fui::TextAlign::Left, questionLines);
  const int16_t ruleY = static_cast<int16_t>(area.y + questionHeight + 8);
  rule(screen, area.x, ruleY, area.width);
  const int16_t answerTop = static_cast<int16_t>(ruleY + toybox::kRule + 12);
  const fui::Rect answer =
      fui::makeRect(area.x, answerTop, area.width, static_cast<int16_t>(area.y + area.height - answerTop));
  return face(screen, answer, model.back, toybox::kBodyFont, model.scroll);
}

void buildImport(toybox::Screen& screen, const ImportModel& model) {
  toyboxChrome(screen, "IMPORT");
  const fui::Rect area = screen.body();
  line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 20), area.width, 60),
       model.title != nullptr ? model.title : "", toybox::kBodyFont, fui::TextAlign::Center, 2);

  char status[96];
  if (model.running) {
    if (model.saving) {
      std::snprintf(status, sizeof(status), "SAVING %d CARDS...", model.imported);
    } else {
      std::snprintf(status, sizeof(status), "READING... %d CARDS", model.imported);
    }
  } else if (model.failed) {
    std::snprintf(status, sizeof(status), "IMPORT FAILED: %s", model.error != nullptr ? model.error : "");
  } else {
    std::snprintf(status, sizeof(status), "IMPORTED %d CARDS.", model.imported);
  }
  line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 110), area.width, 90), status, toybox::kBodyFont,
       fui::TextAlign::Center, 3);

  if (!model.running && !model.failed && (model.skipped > 0 || model.shortened > 0)) {
    char detail[96];
    std::snprintf(detail, sizeof(detail), "%d SKIPPED (EMPTY OR PICTURE-ONLY). %d SHORTENED TO FIT.", model.skipped,
                  model.shortened);
    line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 210), area.width, 60), detail, toybox::kTileFont,
         fui::TextAlign::Center, 2);
  }
  if (!model.running) {
    button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), model.failed ? "BACK" : "OPEN DECK",
           ActionOk);
  }
}

void buildDone(toybox::Screen& screen, const DoneModel& model) {
  toyboxChrome(screen, model.title != nullptr ? model.title : "FLASHCARDS");
  const fui::Rect area = screen.body();
  line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 60), area.width, 60), "SESSION DONE",
       toybox::kDisplayFont, fui::TextAlign::Center);
  char reviewed[48];
  std::snprintf(reviewed, sizeof(reviewed), "%d CARDS REVIEWED. COME BACK TOMORROW.", model.reviewed);
  line(screen, fui::makeRect(area.x, static_cast<int16_t>(area.y + 140), area.width, 90), reviewed, toybox::kBodyFont,
       fui::TextAlign::Center, 3);
  button(screen, screen.takeBottom(toybox::kPillHeight, toybox::kGutter), "BACK TO DECK", ActionOk);
}

}  // namespace flashui
