#pragma once

// Hangman on the device. The thin layer: renderer, input, the card, the shelf.
//
// Everything that decides anything is in HangmanCore, HangmanWords and
// HangmanFlow, which are freestanding. What is left here is reading
// `/Games/hangman/` and turning taps into guesses, and that split is what lets
// the file parsing be tested without a card (host-tests/hangman).

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "HangmanCore.h"
#include "HangmanFlow.h"
#include "HangmanWords.h"

class HangmanActivity final : public Activity {
 public:
  HangmanActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Hangman", renderer, mappedInput) {}
  ~HangmanActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(hangman::Screen next);
  // Scan `/Games/hangman/` for categories. Always leaves at least the built-in
  // one, which is what makes a missing or empty folder a fallback rather than a
  // dead app.
  void loadCategories();
  // Read `index`'s words into `words`, falling back to the built-in list if the
  // file has gone or holds nothing usable since the scan.
  bool loadWords(int index);
  void beginGame(int categoryIndex);
  void playAgain();
  void recordResult();

  hangman::Screen screen = hangman::Screen::Categories;
  hangman::Game game{};
  hangman::Record record;

  hangman::Category categories[hangman::kMaxCategories];
  int categoryCount = 0;
  int currentCategory = -1;
  // True when the scan found no usable file, so the list is the built-in
  // category alone and the picker says so.
  bool fallback = true;

  hangman::WordList words;
  // The index last played in `words`, so the same word does not come up twice
  // running. Reset whenever the category changes, because it indexes THAT list.
  int lastWord = -1;

  int howToPage = 0;
  int categorySelected = -1;

  // Seeded from toybox::seed(), which the simulator pins through CROSSPLAY_SEED
  // so a screenshot recipe can replay a game exactly; see ui/ToyboxSeed.h.
  uint32_t randomState = 0;

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
