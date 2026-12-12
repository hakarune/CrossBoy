#include "FlashcardsActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "../../components/UITheme.h"
#include "../Shelf.h"
#include "../study/StudyStats.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "FlashImport.h"
#include "FlashScreens.h"

namespace {

// Where imported decks live: one Study-format folder each. Ours, so under
// /.crosspoint/ with the rest of the firmware's state.
constexpr char kDeckRoot[] = "/.crosspoint/flashcards";
constexpr char kDeckFolder[] = "/.crosspoint/flashcards/decks";
// Where a reader puts an export to import. Visible in the file browser and
// the web portal; /.crosspoint/flashcards is also read for files put there.
constexpr char kDropFolder[] = "/flashcards";

// Repaint an import's progress no more often than this: every repaint is a
// panel refresh, and an import is minutes of mostly waiting.
constexpr unsigned long kImportPaintMs = 3000;

// A ByteSource over a HalFile. Every read seeks first.
class FileSource final : public study::WritableByteSource {
 public:
  explicit FileSource(HalFile& file) : file_(file), size_(static_cast<uint32_t>(file.size())) {}
  bool read(const uint32_t offset, void* dst, const uint32_t length) override {
    if (length == 0) return true;
    if (offset > size_ || length > size_ - offset || !file_.seekSet(offset)) return false;
    return file_.read(dst, length) == static_cast<int>(length);
  }
  bool write(const uint32_t offset, const void* src, const uint32_t length) override {
    if (length == 0) return true;
    if (offset > size_ || length > size_ - offset || !file_.seekSet(offset)) return false;
    return file_.write(static_cast<const uint8_t*>(src), length) == length;
  }
  bool flush() override {
    file_.flush();
    return true;
  }
  uint32_t size() const override { return size_; }

 private:
  HalFile& file_;
  uint32_t size_;
};

// cards.dat for the queue, read 64 records at a time: a seek per card is
// thousands of seeks for a modest deck.
class ChunkedCards final : public flash::CardSource {
 public:
  ChunkedCards(HalFile& file, const int count) : file_(file), count_(count) {}
  int count() const override { return count_; }
  bool load(const int index, study::CardState& out) override {
    if (index < 0 || index >= count_) return false;
    if (index < first_ || index >= first_ + loaded_) {
      first_ = index - index % kChunk;
      const int want = count_ - first_ < kChunk ? count_ - first_ : kChunk;
      const size_t bytes = static_cast<size_t>(want) * study::kCardRecordSize;
      if (!file_.seekSet(static_cast<size_t>(first_) * study::kCardRecordSize) ||
          file_.read(chunk_, bytes) != static_cast<int>(bytes)) {
        loaded_ = 0;
        return false;
      }
      loaded_ = want;
    }
    const uint8_t* r = chunk_ + (index - first_) * study::kCardRecordSize;
    std::memcpy(&out.ankiCardId, r, 8);
    std::memcpy(&out.stability, r + 8, 4);
    std::memcpy(&out.difficulty, r + 12, 4);
    std::memcpy(&out.dueDay, r + 16, 4);
    std::memcpy(&out.lastReviewDay, r + 20, 4);
    std::memcpy(&out.reps, r + 24, 2);
    std::memcpy(&out.lapses, r + 26, 2);
    out.state = r[28];
    out.stepIndex = r[29];
    out.dueMinute = static_cast<uint16_t>(r[30] | (r[31] << 8));
    return true;
  }

 private:
  static constexpr int kChunk = 64;
  HalFile& file_;
  int count_;
  int first_ = 0;
  int loaded_ = 0;
  uint8_t chunk_[kChunk * study::kCardRecordSize] = {};
};

int64_t now() { return static_cast<int64_t>(time(nullptr)); }

study::Steps stepsOf(const study::DeckMeta& meta) {
  study::Steps steps = study::Steps::defaults();
  if (meta.learnStepCount > 0 || meta.relearnStepCount > 0) {
    steps.learnCount = meta.learnStepCount;
    steps.relearnCount = meta.relearnStepCount;
    for (int i = 0; i < study::kMaxSteps && i < study::kMaxLearningSteps; ++i) {
      steps.learn[i] = meta.learnSteps[i];
      steps.relearn[i] = meta.relearnSteps[i];
    }
  }
  return steps;
}

void upper(char* text) {
  for (char* c = text; *c != '\0'; ++c) {
    if (*c >= 'a' && *c <= 'z') *c = static_cast<char>(*c - 'a' + 'A');
  }
}

bool readSmall(const char* path, uint8_t* out, const size_t capacity, size_t& length) {
  length = 0;
  HalFile file;
  if (!Storage.openFileForRead("FLASH", path, file)) return false;
  const int n = file.read(out, capacity);
  if (n < 0) return false;
  length = static_cast<size_t>(n);
  return true;
}

}  // namespace

FlashcardsActivity::FlashcardsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Flashcards", renderer, mappedInput) {}

FlashcardsActivity::~FlashcardsActivity() = default;

std::unique_ptr<Activity> FlashcardsActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<FlashcardsActivity>(renderer, mappedInput);
}

void FlashcardsActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  Storage.mkdir(kDeckFolder);
  // Made up front so the web portal shows where an export goes.
  Storage.mkdir(kDropFolder);
  scanLibrary();
  view_ = View::Library;
  requestUpdate();
}

void FlashcardsActivity::onExit() {
  importer_.reset();
  closeDeck();
  queue_.reset();
  Activity::onExit();
}

void FlashcardsActivity::goTo(const View next) {
  view_ = next;
  scroll_ = 0;
  requestUpdate();
}

// ---------------------------------------------------------------- library

bool FlashcardsActivity::hasEntryFor(const char* deckDir) const {
  for (int i = 0; i < entryCount_; ++i) {
    if (entries_[i].deck && std::strcmp(entries_[i].path, deckDir) == 0) return true;
  }
  return false;
}

void FlashcardsActivity::addDecks() {
  HalFile root = Storage.open(kDeckFolder);
  if (!root || !root.isDirectory()) return;
  char name[64];
  for (HalFile entry = root.openNextFile(); entry; entry = root.openNextFile()) {
    if (!entry.isDirectory()) continue;
    if (entry.getName(name, sizeof(name)) == 0) continue;
    if (entryCount_ >= kMaxEntries) {
      truncated_ = true;
      break;
    }
    Entry& row = entries_[entryCount_];
    std::snprintf(row.path, sizeof(row.path), "%s/%s", kDeckFolder, name);
    if (!openDeck(row.path)) continue;
    row.deck = true;
    std::snprintf(row.label, sizeof(row.label), "%s", deck_.meta().name[0] != '\0' ? deck_.meta().name : name);
    row.due = counts_.due + counts_.fresh;
    if (row.due > 0) {
      std::snprintf(row.value, sizeof(row.value), "%d DUE", row.due);
    } else {
      std::snprintf(row.value, sizeof(row.value), "DONE");
    }
    dueToday_ += row.due;
    closeDeck();
    ++entryCount_;
  }
  // Alphabetical, so the list does not reshuffle when FAT order changes.
  for (int i = 1; i < entryCount_; ++i) {
    for (int j = i; j > 0 && strcasecmp(entries_[j].label, entries_[j - 1].label) < 0; --j) {
      const Entry swap = entries_[j];
      entries_[j] = entries_[j - 1];
      entries_[j - 1] = swap;
    }
  }
}

void FlashcardsActivity::addSources(const char* folder) {
  HalFile root = Storage.open(folder);
  if (!root || !root.isDirectory()) return;
  char name[96];
  char title[64];
  char slug[48];
  char deckDir[128];
  for (HalFile entry = root.openNextFile(); entry; entry = root.openNextFile()) {
    if (entry.isDirectory()) continue;
    if (entry.getName(name, sizeof(name)) == 0) continue;
    if (flash::sourceKind(name) == flash::SourceKind::None) continue;
    flash::titleFromFileName(name, title, sizeof(title));
    flash::slugify(title, slug, sizeof(slug));
    std::snprintf(deckDir, sizeof(deckDir), "%s/%s", kDeckFolder, slug);
    // Already imported: the deck row stands for it.
    if (hasEntryFor(deckDir)) continue;
    if (entryCount_ >= kMaxEntries) {
      truncated_ = true;
      return;
    }
    Entry& row = entries_[entryCount_++];
    row.deck = false;
    row.due = 0;
    std::snprintf(row.label, sizeof(row.label), "%s", title);
    std::snprintf(row.path, sizeof(row.path), "%s/%s", folder, name);
    std::snprintf(row.value, sizeof(row.value), "IMPORT");
  }
}

void FlashcardsActivity::scanLibrary() {
  entryCount_ = 0;
  truncated_ = false;
  dueToday_ = 0;
  addDecks();
  addSources(kDropFolder);
  addSources(kDeckRoot);
  const int pages = (entryCount_ + flashui::kRowsPerPage - 1) / flashui::kRowsPerPage;
  if (page_ >= pages) page_ = pages > 0 ? pages - 1 : 0;
}

void FlashcardsActivity::openEntry(const int index) {
  if (index < 0 || index >= entryCount_) return;
  const Entry& entry = entries_[index];
  if (!entry.deck) {
    startImport(entry);
    return;
  }
  confirmDelete_ = false;
  unreadable_ = !openDeck(entry.path);
  std::snprintf(deckDir_, sizeof(deckDir_), "%s", entry.path);
  goTo(View::Deck);
}

// ---------------------------------------------------------------- the deck

bool FlashcardsActivity::openDeck(const char* deckDir) {
  closeDeck();
  std::snprintf(deckDir_, sizeof(deckDir_), "%s", deckDir);
  char path[160];
  std::snprintf(path, sizeof(path), "%s/meta.dat", deckDir);
  if (!Storage.openFileForRead("FLASH", path, metaFile_)) return false;
  std::snprintf(path, sizeof(path), "%s/deck.dat", deckDir);
  if (!Storage.openFileForRead("FLASH", path, deckFile_)) return false;
  std::snprintf(path, sizeof(path), "%s/cards.dat", deckDir);
  if (!Storage.openFileForUpdate("FLASH", path, cardsFile_)) return false;
  FileSource meta(metaFile_);
  FileSource deck(deckFile_);
  if (!deck_.openMeta(meta) || !deck_.openDeck(deck)) {
    LOG_ERR("FLASH", "Unreadable deck %s", deckDir);
    return false;
  }
  if (cardsFile_.size() < static_cast<size_t>(deck_.noteCount()) * study::kCardRecordSize) return false;
  deckOpen_ = true;
  refreshCounts();
  return true;
}

void FlashcardsActivity::closeDeck() {
  metaFile_.close();
  deckFile_.close();
  cardsFile_.close();
  deckOpen_ = false;
}

void FlashcardsActivity::refreshCounts() {
  counts_ = flash::Counts{};
  if (!deckOpen_) return;
  today_ = study::dayNumber(deck_.meta(), now());
  char path[160];
  std::snprintf(path, sizeof(path), "%s/today.dat", deckDir_);
  uint8_t bytes[flash::kDayCountsBytes] = {};
  size_t length = 0;
  readSmall(path, bytes, sizeof(bytes), length);
  dayCounts_ = flash::decodeDayCounts(bytes, length, today_);
  if (!queue_) queue_ = makeUniqueNoThrow<flash::Queue>();
  if (!queue_) {
    LOG_ERR("FLASH", "OOM: queue %u bytes", static_cast<unsigned>(sizeof(flash::Queue)));
    return;
  }
  ChunkedCards cards(cardsFile_, deck_.noteCount());
  counts_ = flash::buildQueue(cards, deck_.meta(), dayCounts_, today_,
                              flash::minuteOfDay(deck_.meta(), now(), today_), *queue_);
}

void FlashcardsActivity::saveDayCounts() {
  char path[160];
  std::snprintf(path, sizeof(path), "%s/today.dat", deckDir_);
  uint8_t bytes[flash::kDayCountsBytes];
  flash::encodeDayCounts(dayCounts_, bytes);
  HalFile file;
  if (!Storage.openFileForWrite("FLASH", path, file) || file.write(bytes, sizeof(bytes)) != sizeof(bytes)) {
    LOG_ERR("FLASH", "Could not save %s", path);
  }
}

void FlashcardsActivity::deleteDeck() {
  closeDeck();
  if (!Storage.removeDir(deckDir_)) LOG_ERR("FLASH", "Could not delete %s", deckDir_);
  deckDir_[0] = '\0';
  scanLibrary();
  goTo(View::Library);
}

// ---------------------------------------------------------------- reviewing

void FlashcardsActivity::startReview() {
  if (!deckOpen_ || now() < study::kClockFloor) return;
  refreshCounts();
  reviewed_ = 0;
  if (!showNext()) goTo(View::Done);
}

bool FlashcardsActivity::showNext() {
  if (!queue_) return false;
  const int minute = flash::minuteOfDay(deck_.meta(), now(), today_);
  FileSource deck(deckFile_);
  FileSource cards(cardsFile_);
  for (;;) {
    cardIndex_ = flash::takeNext(*queue_, today_, minute);
    if (cardIndex_ < 0) return false;
    // A card that cannot be read is passed over rather than ending the session.
    if (deck_.loadNote(deck, cardIndex_, note_) && deck_.loadCard(cards, cardIndex_, card_)) break;
    LOG_ERR("FLASH", "Unreadable card %d in %s", cardIndex_, deckDir_);
  }
  revealed_ = false;
  study::Fsrs fsrs(deck_.meta().hasParams() ? deck_.meta().params : nullptr, deck_.meta().desiredRetention);
  fsrs.setMaximumInterval(deck_.meta().maximumInterval);
  const study::Scheduler scheduler(fsrs, stepsOf(deck_.meta()));
  study::Outcome preview[4];
  scheduler.preview(card_, today_, minute, preview);
  for (int i = 0; i < 4; ++i) {
    study::formatDelay(preview[i].delayMinutes, preview[i].intervalDays, intervals_[i], sizeof(intervals_[i]));
    upper(intervals_[i]);
  }
  goTo(View::Card);
  return true;
}

void FlashcardsActivity::answer(const study::Rating rating) {
  if (cardIndex_ < 0 || !revealed_) return;
  const int minute = flash::minuteOfDay(deck_.meta(), now(), today_);
  study::Fsrs fsrs(deck_.meta().hasParams() ? deck_.meta().params : nullptr, deck_.meta().desiredRetention);
  fsrs.setMaximumInterval(deck_.meta().maximumInterval);
  const study::Scheduler scheduler(fsrs, stepsOf(deck_.meta()));
  const study::Outcome outcome = scheduler.answer(card_, rating, today_, minute);
  FileSource cards(cardsFile_);
  if (!deck_.storeCard(cards, cardIndex_, outcome.card)) {
    LOG_ERR("FLASH", "Could not save card %d", cardIndex_);
  }
  cards.flush();
  if (card_.state == static_cast<uint8_t>(study::State::New)) {
    ++dayCounts_.newDone;
  } else if (card_.state == static_cast<uint8_t>(study::State::Review)) {
    ++dayCounts_.reviewsDone;
  }
  dayCounts_.day = today_;
  saveDayCounts();
  ++reviewed_;
  flash::requeue(*queue_, cardIndex_, outcome);
  if (!showNext()) {
    cardIndex_ = -1;
    goTo(View::Done);
  }
}

// ---------------------------------------------------------------- importing

void FlashcardsActivity::startImport(const Entry& entry) {
  char slug[48];
  flash::slugify(entry.label, slug, sizeof(slug));
  std::snprintf(importDir_, sizeof(importDir_), "%s/%s", kDeckFolder, slug);
  std::snprintf(importTitle_, sizeof(importTitle_), "%s", entry.label);
  importer_.reset(new (std::nothrow) flash::Importer());
  importFailed_ = false;
  importRunning_ = importer_ != nullptr && importer_->begin(entry.path, importDir_, importTitle_);
  if (!importRunning_) importFailed_ = true;
  lastPaint_ = millis();
  goTo(View::Import);
}

void FlashcardsActivity::stepImport() {
  if (!importRunning_ || !importer_) return;
  const flash::ImportStep result = importer_->step();
  if (result == flash::ImportStep::Busy) {
    if (millis() - lastPaint_ >= kImportPaintMs) {
      lastPaint_ = millis();
      requestUpdate();
    }
    return;
  }
  importRunning_ = false;
  importFailed_ = result == flash::ImportStep::Failed;
  requestUpdate();
}

// ---------------------------------------------------------------- input

void FlashcardsActivity::loop() {
  namespace fui = freeink::ui;
  using Button = MappedInputManager::Button;

  if (view_ == View::Import && importRunning_) {
    // Back abandons the import; the importer removes what it wrote.
    if (mappedInput.wasReleased(Button::Back)) {
      importer_.reset();
      importRunning_ = false;
      scanLibrary();
      goTo(View::Library);
      return;
    }
    stepImport();
    return;
  }

  bool back = mappedInput.wasReleased(Button::Back);
  fui::ActionEvent event{};
  int tapX = 0;
  int tapY = 0;
  if (!back && interactionsReady_ && mappedInput.wasScreenTapped(tapX, tapY)) {
    fui::InputSnapshot input;
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
    event = interactions_.route(input);
    back = event.action == flashui::ActionBack;
  }

  if (back) {
    switch (view_) {
      case View::Library:
        // The one exit: the shelf decides where Flashcards lands.
        shelf::leave(renderer, mappedInput);
        return;
      case View::Deck:
        if (confirmDelete_) {
          confirmDelete_ = false;
          requestUpdate();
          return;
        }
        closeDeck();
        scanLibrary();
        goTo(View::Library);
        return;
      case View::Card:
      case View::Done:
        refreshCounts();
        goTo(View::Deck);
        return;
      case View::Import:
        importer_.reset();
        scanLibrary();
        goTo(View::Library);
        return;
    }
  }

  const bool up = mappedInput.wasReleased(Button::Up);
  const bool down = mappedInput.wasReleased(Button::Down);
  const bool confirm = mappedInput.wasReleased(Button::Confirm);

  switch (view_) {
    case View::Library: {
      const int pages = (entryCount_ + flashui::kRowsPerPage - 1) / flashui::kRowsPerPage;
      if ((down && page_ + 1 < pages) || (up && page_ > 0)) {
        page_ += down ? 1 : -1;
        requestUpdate();
        return;
      }
      if (event.action == flashui::ActionRow) openEntry(page_ * flashui::kRowsPerPage + event.value);
      return;
    }
    case View::Deck:
      if (event.action == flashui::ActionStart || (confirm && !confirmDelete_)) {
        startReview();
      } else if (event.action == flashui::ActionDelete) {
        confirmDelete_ = true;
        requestUpdate();
      } else if (event.action == flashui::ActionConfirm) {
        deleteDeck();
      } else if (event.action == flashui::ActionCancel) {
        confirmDelete_ = false;
        requestUpdate();
      }
      return;
    case View::Card:
      if ((down && more_) || (up && scroll_ > 0)) {
        scroll_ += down ? 4 : -4;
        if (scroll_ < 0) scroll_ = 0;
        requestUpdate();
        return;
      }
      if (!revealed_) {
        if (event.action == flashui::ActionReveal || confirm) {
          revealed_ = true;
          scroll_ = 0;
          requestUpdate();
        }
        return;
      }
      if (event.action == flashui::ActionRate && event.value >= 1 && event.value <= 4) {
        answer(static_cast<study::Rating>(event.value));
      } else if (confirm) {
        answer(study::Rating::Good);
      } else if (mappedInput.wasReleased(Button::Left)) {
        answer(study::Rating::Again);
      } else if (mappedInput.wasReleased(Button::Right)) {
        answer(study::Rating::Easy);
      }
      return;
    case View::Import:
      if (event.action == flashui::ActionOk || confirm) {
        const bool opened = !importFailed_;
        importer_.reset();
        scanLibrary();
        if (opened) {
          confirmDelete_ = false;
          unreadable_ = !openDeck(importDir_);
          goTo(View::Deck);
        } else {
          goTo(View::Library);
        }
      }
      return;
    case View::Done:
      if (event.action == flashui::ActionOk || confirm) {
        refreshCounts();
        goTo(View::Deck);
      }
      return;
  }
}

// ---------------------------------------------------------------- render

void FlashcardsActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, device, noInput, interactions_);
  toybox::Screen screen(frame);

  switch (view_) {
    case View::Library: {
      flashui::LibraryRow rows[flashui::kRowsPerPage];
      const int first = page_ * flashui::kRowsPerPage;
      int count = 0;
      for (int i = first; i < entryCount_ && count < flashui::kRowsPerPage; ++i, ++count) {
        rows[count].label = entries_[i].label;
        rows[count].value = entries_[i].value;
      }
      flashui::LibraryModel model;
      model.rows = rows;
      model.count = count;
      model.page = page_;
      model.pages = entryCount_ > 0 ? (entryCount_ + flashui::kRowsPerPage - 1) / flashui::kRowsPerPage : 1;
      model.dueToday = dueToday_;
      model.truncated = truncated_;
      flashui::buildLibrary(screen, model);
      break;
    }
    case View::Deck: {
      flashui::DeckModel model;
      model.title = deckOpen_ && deck_.meta().name[0] != '\0' ? deck_.meta().name : "DECK";
      model.due = counts_.due;
      model.fresh = counts_.fresh;
      model.total = counts_.total;
      model.reviewedToday = dayCounts_.newDone + dayCounts_.reviewsDone;
      model.clockUnset = now() < study::kClockFloor;
      model.confirmDelete = confirmDelete_;
      model.unreadable = unreadable_ || !deckOpen_;
      flashui::buildDeck(screen, model);
      break;
    }
    case View::Card: {
      flashui::CardModel model;
      model.title = deck_.meta().name;
      model.front = note_.field(study::Field::Headword);
      model.back = note_.field(study::Field::Meaning);
      model.revealed = revealed_;
      model.remaining = queue_ ? queue_->remaining() + 1 : 0;
      for (int i = 0; i < 4; ++i) model.intervals[i] = intervals_[i];
      model.scroll = scroll_;
      more_ = flashui::buildCard(screen, model);
      break;
    }
    case View::Import: {
      flashui::ImportModel model;
      model.title = importTitle_;
      model.running = importRunning_;
      model.failed = importFailed_;
      if (importer_) {
        model.saving = importer_->phase() == flash::ImportPhase::Saving;
        model.imported = static_cast<int>(importer_->imported());
        model.skipped = static_cast<int>(importer_->skipped());
        model.shortened = static_cast<int>(importer_->shortened());
        model.error = importer_->error();
      } else {
        model.error = "OUT OF MEMORY";
      }
      flashui::buildImport(screen, model);
      break;
    }
    case View::Done: {
      flashui::DoneModel model;
      model.title = deck_.meta().name;
      model.reviewed = reviewed_;
      flashui::buildDone(screen, model);
      break;
    }
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Flashcards");
  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
