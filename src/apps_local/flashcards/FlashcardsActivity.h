#pragma once

// Flashcards on the device: imports Anki (.apkg, .colpkg, .anki2) and text
// (.csv, .tsv, .txt) exports and reviews them with Study's FSRS scheduler.
// Ported from CrossNext (MIT); see FlashCore.h for what is shared with Study
// and docs/apps/flashcards.md for the user's side.
//
// The thin layer: the card, the input, the shelf. Everything that decides
// anything is in FlashCore and FlashScreens, which are host-tested.

#include <HalStorage.h>

#include <memory>

#include "../../activities/Activity.h"
#include "../study/StudyDeck.h"
#include "../study/StudyFsrs.h"
#include "../study/StudyScheduler.h"
#include "../ui/ToyboxScreen.h"
#include "FlashCore.h"

namespace flash {
class Importer;
}

class FlashcardsActivity final : public Activity {
 public:
  FlashcardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~FlashcardsActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Library, Deck, Card, Import, Done };

  // One library row: an installed deck or a file waiting to be imported.
  struct Entry {
    char label[64];
    char path[128];  // the deck's folder, or the source file
    char value[16];
    bool deck;
    int due;
  };
  static constexpr int kMaxEntries = 40;

  void goTo(View next);
  void scanLibrary();
  void addDecks();
  void addSources(const char* folder);
  bool hasEntryFor(const char* deckDir) const;
  void openEntry(int index);

  bool openDeck(const char* deckDir);
  void closeDeck();
  void refreshCounts();
  void startReview();
  bool showNext();
  void answer(study::Rating rating);
  void saveDayCounts();
  void deleteDeck();

  void startImport(const Entry& entry);
  void stepImport();

  View view_ = View::Library;
  Entry entries_[kMaxEntries] = {};
  int entryCount_ = 0;
  bool truncated_ = false;
  int page_ = 0;
  int dueToday_ = 0;

  // The open deck.
  char deckDir_[128] = "";
  study::StudyDeck deck_;
  HalFile metaFile_, deckFile_, cardsFile_;
  bool deckOpen_ = false;
  bool unreadable_ = false;
  flash::DayCounts dayCounts_;
  flash::Counts counts_;
  int today_ = 0;
  bool confirmDelete_ = false;

  // The session.
  std::unique_ptr<flash::Queue> queue_;
  study::Note note_;
  study::CardState card_;
  int cardIndex_ = -1;
  bool revealed_ = false;
  int scroll_ = 0;
  bool more_ = false;
  int reviewed_ = 0;
  char intervals_[4][12] = {};

  // The import.
  std::unique_ptr<flash::Importer> importer_;
  char importTitle_[64] = "";
  char importDir_[128] = "";
  bool importRunning_ = false;
  bool importFailed_ = false;
  unsigned long lastPaint_ = 0;

  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
