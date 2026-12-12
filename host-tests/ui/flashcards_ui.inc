// Flashcards' screens. Included by test_ui.cpp just above main(), so it uses
// that file's FakeTarget, Rendered, CHECK and drewText, and every render here
// also passes through the chrome probe. Kept in its own file so the suite's
// main file gains two lines rather than a block other branches also append to.

#include "../../src/apps_local/flashcards/FlashScreens.h"

namespace flashtest {

template <typename Model, typename Build>
void render(Rendered& out, const Model& model, Build build) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  build(screen, model);
}

// buildCard, keeping what it returns: whether the face runs past the bottom.
bool buildMore(Rendered& out, const flashui::CardModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  return flashui::buildCard(screen, model);
}

// Where the control carrying `action` (and `value`) was registered, so a test
// can tap the middle of it.
bool centreOf(const Rendered& out, const fui::ActionId action, const int16_t value, int& x, int& y) {
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    const auto& hit = out.interactions.data()[i];
    if (hit.action != action || hit.value != value) continue;
    x = hit.rect.x + hit.rect.width / 2;
    y = hit.rect.y + hit.rect.height / 2;
    return true;
  }
  return false;
}

void emptyLibrarySaysWhereFilesGo() {
  Rendered out;
  flashui::LibraryModel model;
  render(out, model, flashui::buildLibrary);
  CHECK(drewText(out, "FLASHCARDS"));
  CHECK(drewText(out, "/FLASHCARDS/"));
  CHECK(out.has(flashui::ActionBack));
  CHECK(!out.has(flashui::ActionRow));
}

void libraryRowsOpenTheirOwnIndex() {
  Rendered out;
  const flashui::LibraryRow rows[] = {{"Spanish verbs", "12 DUE"}, {"Capitals", "DONE"}, {"Kanji N5", "IMPORT"}};
  flashui::LibraryModel model;
  model.rows = rows;
  model.count = 3;
  model.page = 1;
  model.pages = 2;
  model.dueToday = 12;
  render(out, model, flashui::buildLibrary);
  CHECK(drewText(out, "Spanish verbs"));
  CHECK(drewText(out, "IMPORT"));
  CHECK(drewText(out, "12 DUE TODAY"));
  CHECK(drewText(out, "2 OF 2"));
  for (int16_t row = 0; row < 3; ++row) {
    int x = 0;
    int y = 0;
    CHECK(centreOf(out, flashui::ActionRow, row, x, y));
    const fui::ActionEvent event = out.tap(x, y);
    CHECK(event.action == flashui::ActionRow && event.value == row);
  }
}

void deckOffersReviewOnlyWhenSomethingIsDue() {
  {
    Rendered out;
    flashui::DeckModel model;
    model.title = "Spanish verbs";
    model.due = 3;
    model.fresh = 20;
    model.total = 400;
    render(out, model, flashui::buildDeck);
    CHECK(drewText(out, "Spanish verbs"));
    CHECK(drewText(out, "400"));
    CHECK(drewLabelWhole(out, "START REVIEW"));
    CHECK(drewLabelWhole(out, "DELETE DECK"));
    int x = 0;
    int y = 0;
    CHECK(centreOf(out, flashui::ActionStart, 0, x, y));
    CHECK(out.tap(x, y).action == flashui::ActionStart);
  }
  {
    // Nothing left today: the button stays where it was but cannot be used.
    Rendered out;
    flashui::DeckModel model;
    model.title = "Spanish verbs";
    model.total = 400;
    model.reviewedToday = 23;
    render(out, model, flashui::buildDeck);
    CHECK(drewText(out, "ALL DONE FOR TODAY. 23 REVIEWED."));
    int x = 0;
    int y = 0;
    if (centreOf(out, flashui::ActionStart, 0, x, y)) CHECK(out.tap(x, y).action != flashui::ActionStart);
  }
  {
    Rendered out;
    flashui::DeckModel model;
    model.title = "Spanish verbs";
    model.due = 3;
    model.clockUnset = true;
    render(out, model, flashui::buildDeck);
    CHECK(drewText(out, "THE CLOCK IS NOT SET"));
  }
}

void deleteAsksFirst() {
  Rendered out;
  flashui::DeckModel model;
  model.title = "Spanish verbs";
  model.confirmDelete = true;
  render(out, model, flashui::buildDeck);
  CHECK(drewText(out, "DELETE THIS DECK?"));
  CHECK(out.has(flashui::ActionConfirm));
  CHECK(out.has(flashui::ActionCancel));
  CHECK(!out.has(flashui::ActionStart));
}

void questionThenFourRatings() {
  flashui::CardModel model;
  model.title = "Spanish verbs";
  model.front = "hablar";
  model.back = "to speak";
  model.remaining = 23;
  {
    Rendered out;
    render(out, model, flashui::buildCard);
    CHECK(drewText(out, "hablar"));
    CHECK(!drewText(out, "to speak"));
    CHECK(drewText(out, "23 LEFT"));
    CHECK(out.has(flashui::ActionReveal));
    CHECK(!out.has(flashui::ActionRate));
  }
  model.revealed = true;
  model.intervals[0] = "1M";
  model.intervals[1] = "6M";
  model.intervals[2] = "10M";
  model.intervals[3] = "4D";
  Rendered out;
  render(out, model, flashui::buildCard);
  CHECK(drewText(out, "hablar"));
  CHECK(drewText(out, "to speak"));
  CHECK(drewText(out, "4D"));
  static const char* const kLabels[] = {"AGAIN", "HARD", "GOOD", "EASY"};
  for (int16_t rating = 1; rating <= 4; ++rating) {
    CHECK(drewLabelWhole(out, kLabels[rating - 1]));
    int x = 0;
    int y = 0;
    CHECK(centreOf(out, flashui::ActionRate, rating, x, y));
    const fui::ActionEvent event = out.tap(x, y);
    CHECK(event.action == flashui::ActionRate && event.value == rating);
  }
}

void aLongAnswerSaysThereIsMore() {
  std::string longText;
  for (int i = 0; i < 600; ++i) longText += "word ";
  flashui::CardModel model;
  model.front = "q";
  model.back = longText.c_str();
  model.revealed = true;
  {
    Rendered out;
    flashui::CardModel shortModel = model;
    shortModel.back = "short";
    CHECK(!flashtest::buildMore(out, shortModel));
  }
  Rendered out;
  CHECK(buildMore(out, model));
  // Scrolled far enough, the last line is on screen and there is no more.
  Rendered scrolled;
  model.scroll = 1000;
  CHECK(!buildMore(scrolled, model));
}

void importReportsProgressThenResult() {
  {
    Rendered out;
    flashui::ImportModel model;
    model.title = "Spanish verbs";
    model.imported = 120;
    render(out, model, flashui::buildImport);
    CHECK(drewText(out, "READING... 120 CARDS"));
    CHECK(!out.has(flashui::ActionOk));
  }
  {
    Rendered out;
    flashui::ImportModel model;
    model.title = "Spanish verbs";
    model.running = false;
    model.imported = 400;
    model.skipped = 2;
    render(out, model, flashui::buildImport);
    CHECK(drewText(out, "IMPORTED 400 CARDS."));
    CHECK(drewText(out, "2 SKIPPED"));
    CHECK(drewLabelWhole(out, "OPEN DECK"));
  }
  {
    Rendered out;
    flashui::ImportModel model;
    model.title = "broken";
    model.running = false;
    model.failed = true;
    model.error = "NOT AN ANKI PACKAGE";
    render(out, model, flashui::buildImport);
    CHECK(drewText(out, "IMPORT FAILED: NOT AN ANKI PACKAGE"));
    CHECK(drewLabelWhole(out, "BACK"));
  }
}

void sessionDoneGoesBackToTheDeck() {
  Rendered out;
  flashui::DoneModel model;
  model.title = "Spanish verbs";
  model.reviewed = 23;
  render(out, model, flashui::buildDone);
  CHECK(drewText(out, "23 CARDS REVIEWED"));
  CHECK(out.has(flashui::ActionOk));
  CHECK(out.has(flashui::ActionBack));
}

void run() {
  emptyLibrarySaysWhereFilesGo();
  libraryRowsOpenTheirOwnIndex();
  deckOffersReviewOnlyWhenSomethingIsDue();
  deleteAsksFirst();
  questionThenFourRatings();
  aLongAnswerSaysThereIsMore();
  importReportsProgressThenResult();
  sessionDoneGoesBackToTheDeck();
}

}  // namespace flashtest
