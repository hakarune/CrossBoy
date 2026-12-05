#include "HangmanActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"
#include "HangmanScreens.h"

namespace hm = hangman;

namespace {

// Where a card's word lists live. PLAN.md names this folder, and the web
// portal's file manager already reaches `/Games/`, so a list can be put there
// from a phone with no new server code.
constexpr char kWordDir[] = "/Games/hangman";
constexpr char kExt[] = ".txt";

// The biggest word file read in one go. A list is one short word per line, so
// 96 words at the 18-letter maximum plus newlines is well under this; a file
// larger than this is read as far as it fits, which still yields words.
constexpr size_t kMaxFileBytes = 4096;

bool endsWithExt(const char* name) {
  const size_t length = std::strlen(name);
  const size_t extLength = std::strlen(kExt);
  if (length <= extLength) return false;
  // Case-insensitive, because a card written on a desktop may hold ".TXT".
  for (size_t i = 0; i < extLength; ++i) {
    char a = name[length - extLength + i];
    const char b = kExt[i];
    if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
    if (a != b) return false;
  }
  return true;
}

}  // namespace

std::unique_ptr<Activity> HangmanActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<HangmanActivity>(renderer, mappedInput);
}

void HangmanActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  screen = hm::Screen::Categories;
  categorySelected = -1;
  randomState = toybox::seed();
  loadCategories();
  requestUpdate();
}

void HangmanActivity::goTo(const hm::Screen next) {
  screen = next;
  requestUpdate();
}

void HangmanActivity::loadCategories() {
  categoryCount = 0;
  fallback = true;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // Created if missing, so the folder is discoverable from the web portal's
  // file manager before anybody has put a list in it. PLAN.md asks for the
  // ROM folder to be created for the Game Boy app for the same reason.
  Storage.mkdir(kWordDir);

  auto dir = Storage.open(kWordDir);
  if (dir && dir.isDirectory()) {
    auto name = makeUniqueNoThrow<char[]>(96);
    if (!name) {
      LOG_ERR("HANGMAN", "OOM: name buffer");
    } else {
      for (auto entry = dir.openNextFile(); entry && categoryCount < hm::kMaxCategories; entry = dir.openNextFile()) {
        if (entry.isDirectory()) continue;
        entry.getName(name.get(), 96);
        if (!endsWithExt(name.get())) continue;

        hm::Category& category = categories[categoryCount];
        if (!hm::categoryNameFromPath(name.get(), category.name)) continue;
        std::snprintf(category.path, sizeof(category.path), "%s/%s", kWordDir, name.get());
        category.builtIn = false;

        // Read it NOW rather than at pick time, because the picker shows each
        // category's word count and a file holding nothing usable must not
        // appear as a category at all: a row that opens and immediately falls
        // back to the built-in list is worse than a row that is not there.
        auto buffer = makeUniqueNoThrow<char[]>(kMaxFileBytes);
        if (!buffer) {
          LOG_ERR("HANGMAN", "OOM: %u bytes", static_cast<unsigned>(kMaxFileBytes));
          continue;
        }
        const size_t read = Storage.readFileToBuffer(category.path, buffer.get(), kMaxFileBytes);
        if (read == 0) continue;
        hm::WordList probe;
        const int found = hm::parseWordList(buffer.get(), read, probe);
        if (found <= 0) {
          LOG_INF("HANGMAN", "%s held no usable words", category.path);
          continue;
        }
        category.words = found;
        ++categoryCount;
        fallback = false;
      }
    }
  }
#endif

  // The built-in category, always last and always present. This is the whole
  // fallback: an empty or missing folder, a card full of junk, or no card at
  // all still leaves a playable row, which is what PLAN.md's acceptance asks
  // for.
  if (categoryCount < hm::kMaxCategories) {
    hm::Category& category = categories[categoryCount];
    std::snprintf(category.name, sizeof(category.name), "%s", hm::builtInCategoryName());
    category.path[0] = '\0';
    category.builtIn = true;
    hm::WordList probe;
    hm::builtInWords(probe);
    category.words = probe.count;
    ++categoryCount;
  }
}

bool HangmanActivity::loadWords(const int index) {
  words.count = 0;
  lastWord = -1;
  if (index < 0 || index >= categoryCount) return false;

  const hm::Category& category = categories[index];
  if (!category.builtIn) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
    auto buffer = makeUniqueNoThrow<char[]>(kMaxFileBytes);
    if (buffer) {
      const size_t read = Storage.readFileToBuffer(category.path, buffer.get(), kMaxFileBytes);
      if (read > 0) hm::parseWordList(buffer.get(), read, words);
    } else {
      LOG_ERR("HANGMAN", "OOM: %u bytes", static_cast<unsigned>(kMaxFileBytes));
    }
#endif
  }

  // A file that has gone or emptied since the scan falls back rather than
  // leaving the player on a screen with nothing to guess. The scan already
  // refuses an unusable file, so reaching here means the card changed under us.
  if (words.count == 0) {
    hm::builtInWords(words);
    if (!category.builtIn) LOG_INF("HANGMAN", "%s is gone; using the built-in list", category.path);
  }
  return words.count > 0;
}

void HangmanActivity::beginGame(const int categoryIndex) {
  if (!loadWords(categoryIndex)) {
    LOG_ERR("HANGMAN", "no words at all, which the built-in list should make impossible");
    return;
  }
  currentCategory = categoryIndex;
  playAgain();
}

void HangmanActivity::playAgain() {
  const int which = hm::pickWord(words, randomState, lastWord);
  if (which < 0) return;
  if (!hm::start(game, words.words[which])) {
    // The parser accepts only words the rules can start on, so this is
    // unreachable from a parsed list. Logged rather than asserted because the
    // honest failure is staying on the picker, not stopping the device.
    LOG_ERR("HANGMAN", "the rules refused a parsed word: %s", words.words[which]);
    return;
  }
  lastWord = which;
  goTo(hm::Screen::Board);
}

void HangmanActivity::recordResult() { hm::record(record, game.outcome); }

void HangmanActivity::loop() {
  namespace fui = freeink::ui;

  // An app never names where Back goes; the shelf puts it back in whichever
  // folder opened it. See docs/shelf.md. The global back-swipe gesture arrives
  // as Button::Back too, and on the X4 Pro it is the only way out.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (hm::leavesApp(screen)) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    goTo(hm::back(screen));
    return;
  }

  // HOW TO PLAY pages on the two side keys, the way every other toybox how-to
  // does. NEXT stays tappable: a button is never the only route.
  if (screen == hm::Screen::HowTo) {
    const bool forward = mappedInput.wasReleased(MappedInputManager::Button::Down);
    const bool backward = mappedInput.wasReleased(MappedInputManager::Button::Up);
    if (forward || backward) {
      const int pages = hmui::howToPages();
      howToPage = (howToPage + (forward ? 1 : pages - 1)) % pages;
      requestUpdate();
      return;
    }
  }

  if (screen == hm::Screen::Board && hm::over(game)) {
    recordResult();
    goTo(hm::Screen::Result);
    return;
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  // The keyboard is twenty-six keys against a twenty-four slot interaction
  // buffer, so it is hit-tested from the geometry that drew it, before the
  // registered controls. Connect Four's board does the same for the same
  // reason; see HangmanScreens.h.
  if (screen == hm::Screen::Board) {
    const fui::DeviceContext device = toybox::makeTarget(renderer).deviceContext();
    const int key = hmui::keyAt(device, tapX, tapY);
    if (key >= 0) {
      const char letter = static_cast<char>('A' + key);
      // The rules are the gate. A letter already asked for is Rejected and
      // changes nothing, and it must NOT repaint: a refresh that leaves the
      // screen identical is a visible blink saying something happened when
      // nothing did.
      if (hm::guess(game, letter) == hm::Guess::Rejected) return;
      requestUpdate();
      return;
    }
  }

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case hmui::ActionCategoryRow:
      // -1 is HOW TO PLAY, which is the one value no category index can take.
      if (event.value < 0) {
        howToPage = 0;
        goTo(hm::Screen::HowTo);
        return;
      }
      categorySelected = event.value;
      beginGame(event.value);
      return;

    case hmui::ActionHowToNext:
      if (howToPage + 1 < hmui::howToPages()) {
        ++howToPage;
        requestUpdate();
        return;
      }
      goTo(hm::Screen::Categories);
      return;

    case hmui::ActionAgain:
      // Another word from the SAME category, not back to the picker: PLAY
      // AGAIN after a word means another word, and the category was already
      // chosen.
      playAgain();
      return;

    case hmui::ActionDone:
      goTo(hm::Screen::Categories);
      return;

    default:
      return;
  }
}

void HangmanActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  const char* categoryName =
      (currentCategory >= 0 && currentCategory < categoryCount) ? categories[currentCategory].name : nullptr;

  switch (screen) {
    case hm::Screen::Categories: {
      hmui::CategoryRow rows[hm::kMaxCategories];
      for (int i = 0; i < categoryCount; ++i) {
        rows[i].name = categories[i].name;
        rows[i].builtIn = categories[i].builtIn;
        // Counted during the scan. Re-reading every file to draw the picker
        // would be an SD read per row per paint.
        rows[i].words = categories[i].words;
      }
      hmui::CategoriesModel model;
      model.rows = rows;
      model.count = categoryCount;
      model.selected = categorySelected;
      model.record = record;
      model.fallback = fallback;
      hmui::buildCategories(surface, model);
      break;
    }
    case hm::Screen::HowTo: {
      hmui::HowToModel model;
      model.page = howToPage;
      hmui::buildHowTo(surface, model);
      break;
    }
    case hm::Screen::Board: {
      hmui::BoardModel model;
      model.game = game;
      model.category = categoryName;
      hmui::buildBoard(surface, model);
      break;
    }
    case hm::Screen::Result: {
      hmui::ResultModel model;
      model.game = game;
      model.outcome = game.outcome;
      model.category = categoryName;
      model.record = record;
      hmui::buildResult(surface, model);
      break;
    }
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Hangman");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
