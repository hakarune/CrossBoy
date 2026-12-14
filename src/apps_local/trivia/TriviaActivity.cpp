#include "TriviaActivity.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>
#include <WiFi.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../CrossPointSettings.h"
#include "../../activities/network/WifiSelectionActivity.h"
#include "../../components/UITheme.h"
#include "../../network/HttpDownloader.h"
#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "TriviaBuild.h"

namespace fui = freeink::ui;

namespace {

constexpr const char* kDir = "/trivia";
constexpr const char* kPackPath = "/trivia/pack.dat";
constexpr const char* kPartPath = "/trivia/pack.dat.part";
// WHERE A PACK COMES FROM. Nobody's server by default:
//  - a pack.dat already on the card (copied there by hand) is simply opened;
//  - /trivia/source.txt, when present, names a folder on the web the owner
//    chose (their own GitHub release or repository, for example) holding
//    pack.dat and pack.json, and GET / SYNC fetch from there;
//  - with neither, GET builds a pack on the device from Open Trivia DB
//    (opentdb.com, CC BY-SA 4.0), which needs no account and no pack host.
constexpr const char* kSourcePath = "/trivia/source.txt";
constexpr const char* kStatePath = "/trivia/pack.state";
// Which build this card holds, and the reports waiting to go up.
constexpr const char* kMetaPath = "/trivia/pack.meta";
constexpr const char* kReportsPath = "/trivia/reports.dat";

// A flagged question is hidden on this device and nowhere else: CrossRetro sends
// no reports. The queue file is kept only so an older card's queue still opens.

// The owner's pack folder from /trivia/source.txt, ending in '/', or "".
std::string packSource() {
  HalFile file;
  if (!Storage.openFileForRead("TRIVIA", kSourcePath, file)) return {};
  char buf[200] = {};
  const int n = file.read(reinterpret_cast<uint8_t*>(buf), sizeof(buf) - 1);
  file.close();
  std::string url(buf, n > 0 ? static_cast<size_t>(n) : 0);
  if (url.rfind("\xEF\xBB\xBF", 0) == 0) url.erase(0, 3);
  const size_t eol = url.find_first_of("\r\n");
  if (eol != std::string::npos) url.resize(eol);
  while (!url.empty() && (url.back() == ' ' || url.back() == '\t')) url.pop_back();
  size_t lead = 0;
  while (lead < url.size() && (url[lead] == ' ' || url[lead] == '\t')) ++lead;
  url.erase(0, lead);
  if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return {};
  if (url.back() != '/') url += '/';
  return url;
}

// One byte: the difficulty filter. It lived only in the activity, which is
// deleted on exit, so leaving Trivia and coming back silently put a player who
// had chosen Level 4 back on "Any" with nothing on screen to say so.
constexpr const char* kPrefsPath = "/trivia/prefs";

// A ByteSource over a HalFile. Every read seeks first: an index entry and the
// record it points at are in different places, so sequential reads are the
// exception rather than the rule.
class FileSource final : public trivia::WritableByteSource {
 public:
  void attach(HalFile& file) {
    file_ = &file;
    size_ = static_cast<uint32_t>(file.size());
    // CLEARED, not left. attach() is the "fixed width" case and attachGrowing()
    // the appending one; without this a source that was once growing stays
    // growing, and pack.state -- which must never grow -- becomes growable on a
    // path nothing tests.
    grow_ = false;
  }
  bool read(const uint32_t offset, void* dst, const uint32_t length) override {
    if (length == 0) return true;
    if (file_ == nullptr || offset > size_ || offset + length > size_) return false;
    if (!file_->seekSet(offset)) return false;
    return file_->read(dst, length) == static_cast<int>(length);
  }
  // pack.state is fixed width and must never grow; the report queue appends.
  // The difference is a property of the FILE, so it is set when the source is
  // attached rather than inferred at each write -- a source that decided per
  // call would let a bug in one file silently extend the other.
  void attachGrowing(HalFile& file) {
    attach(file);
    grow_ = true;
  }
  bool write(const uint32_t offset, const void* src, const uint32_t length) override {
    if (length == 0) return true;
    if (file_ == nullptr) return false;
    if (offset + length > size_) {
      if (!grow_) return false;
    }
    if (!file_->seekSet(offset)) return false;
    if (file_->write(static_cast<const uint8_t*>(src), length) != length) return false;
    if (offset + length > size_) size_ = offset + length;
    return true;
  }
  bool flush() override {
    // A null handle is the one failure this CAN report, and it is worth
    // reporting: writeHeader ends in `&& source_->flush()`.
    if (file_ == nullptr) return false;
    // Beyond that it cannot. HalFile::flush returns void (HalStorage.h:122), so
    // an SD failure here is invisible to every caller -- said plainly rather
    // than left as a `return true` that reads like a checked success. A torn
    // queue is caught on the next open instead, by the magic, the version, the
    // entry-size remainder and the sent-cursor bound.
    file_->flush();
    return true;
  }
  uint32_t size() const override { return size_; }

 private:
  HalFile* file_ = nullptr;
  uint32_t size_ = 0;
  bool grow_ = false;
};

HalFile g_packFile;
HalFile g_stateFile;
HalFile g_reportFile;
FileSource g_packSource;
FileSource g_stateSource;
FileSource g_reportSource;

// The rows of the WHY? list, and the two that are conditional.
//
// `us` only appears when US questions are OFF, because with the toggle off the
// chooser already skips marked records -- so a US question a player MEETS is
// one the pack failed to mark, which is a one-byte repair rather than a taste
// report. With the toggle on, the player asked for these and reporting one is
// not a defect. `giveaway` only appears in solo, because quizmaster draws no
// options for it to be about.
struct ReasonRow {
  const char* label;
  trivia::Reason reason;
  bool soloOnly;
  bool usOnly;
};
// LABELS ARE MEASURED, NOT COUNTED. Two of these overran the row and were cut
// mid-word ("ONLY A LOCAL COULD KN...") in the first render. Character count
// does not predict it: "THE OPTIONS GIVE IT AWAY" is 24 characters and fits,
// while "ONLY A LOCAL COULD KNOW" is 23 and did not -- the wide round glyphs
// cost more than the count suggests. Re-render after changing any of these.
constexpr ReasonRow kReasonRows[] = {
    {"WRONG ANSWER", trivia::Reason::Wrong, false, false},
    {"MAKES NO SENSE", trivia::Reason::Nonsense, false, false},
    {"THE OPTIONS GIVE IT AWAY", trivia::Reason::Giveaway, true, false},
    {"MORE THAN ONE FITS", trivia::Reason::Ambiguous, false, false},
    {"OUT OF DATE", trivia::Reason::Outdated, false, false},
    {"BROKEN TEXT", trivia::Reason::Broken, false, false},
    {"ONLY LOCALS KNOW", trivia::Reason::Regional, false, false},
    {"THIS IS A US QUESTION", trivia::Reason::Us, false, true},
    {"TOO HARD", trivia::Reason::Hard, false, false},
    {"TOO EASY", trivia::Reason::Easy, false, false},
};

}  // namespace

std::unique_ptr<Activity> TriviaActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<TriviaActivity>(renderer, mappedInput);
}

bool TriviaActivity::ensureState(const uint32_t count) {
  g_stateFile = Storage.open(kStatePath, O_RDWR);
  if (!g_stateFile.isOpen() || static_cast<uint32_t>(g_stateFile.size()) != count) {
    // Missing, or a DIFFERENT length from the pack because the pack was
    // replaced under it. Rewriting loses which questions have been seen, which
    // is the right trade: reading a stale byte for a question it does not
    // describe is worse.
    //
    // `!=`, not `<`. A pack that SHRANK left a longer state file, size() >= count
    // held, and every byte was reused against a pack whose record order had
    // changed -- so SEEN bits deprioritised arbitrary questions and, worse,
    // FLAGGED bits made arbitrary questions permanently unservable with no way
    // for the player to clear them. Both this call site and PackState::open
    // check the length; the guard is at the boundary as well as at the caller
    // because this is the only caller today and will not be the last.
    HalFile fresh;
    if (!Storage.openFileForWrite("TRIVIA", kStatePath, fresh)) {
      LOG_ERR("TRIVIA", "Cannot create %s", kStatePath);
      return false;
    }
    uint8_t zeros[256] = {};
    for (uint32_t written = 0; written < count;) {
      const uint32_t chunk = (count - written) < sizeof(zeros) ? (count - written) : sizeof(zeros);
      if (fresh.write(zeros, chunk) != chunk) {
        LOG_ERR("TRIVIA", "Short write creating %s", kStatePath);
        return false;
      }
      written += chunk;
    }
    fresh.flush();
    fresh.close();
    g_stateFile = Storage.open(kStatePath, O_RDWR);
  }
  if (!g_stateFile.isOpen()) return false;
  g_stateSource.attach(g_stateFile);
  return state_.open(g_stateSource, count);
}

bool TriviaActivity::openPack() {
  if (!Storage.openFileForRead("TRIVIA", kPackPath, g_packFile)) {
    LOG_ERR("TRIVIA", "No pack at %s", kPackPath);
    return false;
  }
  g_packSource.attach(g_packFile);
  if (!pack_.open(g_packSource)) {
    LOG_ERR("TRIVIA", "%s is not a readable trivia pack", kPackPath);
    return false;
  }
  if (!ensureState(pack_.count())) return false;
  openReports(pack_.count(), g_packSource.size());
  chooser_.begin(pack_, state_, rng_);
  return true;
}

// Reads which build this card holds, then opens the outbound queue against it.
//
// Both halves fail benignly and on purpose. A missing or disagreeing pack.meta
// means "I hold a pack and do not know which build", which stops reports being
// QUEUED rather than stopping play: a report that cannot name its pack can
// never be resolved, and one that names the wrong pack is worse than none --
// it resolves through another build's index map and deletes a question nobody
// reported. HIDE still works throughout; only the outbound copy is withheld.
void TriviaActivity::openReports(const uint32_t count, const uint32_t packBytes) {
  meta_ = trivia::PackMeta{};
  HalFile metaFile = Storage.open(kMetaPath, O_RDONLY);
  if (metaFile.isOpen() && metaFile.size() > 0 && metaFile.size() < 512) {
    char text[512] = {};
    const int read = metaFile.read(text, static_cast<size_t>(metaFile.size()));
    if (read > 0) meta_ = trivia::parseMeta(text, static_cast<size_t>(read), count, packBytes);
  }
  if (!meta_.valid) {
    // Closed, not merely left alone. Returning early used to leave reports_
    // open against the PREVIOUS pack -- exactly what a successful in-app
    // download produces, since it reopens the pack and the old meta then fails
    // its own count/bytes check.
    reports_ = trivia::ReportQueue{};
    g_reportFile.close();
    LOG_INF("TRIVIA", "Pack build unknown; reports are held until a sync settles it");
    return;
  }

  g_reportFile = Storage.open(kReportsPath, O_RDWR);
  if (!g_reportFile.isOpen()) {
    HalFile fresh;
    if (!Storage.openFileForWrite("TRIVIA", kReportsPath, fresh)) {
      LOG_ERR("TRIVIA", "Cannot create %s", kReportsPath);
      return;
    }
    fresh.flush();
    fresh.close();
    g_reportFile = Storage.open(kReportsPath, O_RDWR);
    if (!g_reportFile.isOpen()) return;
  }
  g_reportSource.attachGrowing(g_reportFile);
  const trivia::QueueOpen opened = reports_.open(g_reportSource, meta_.id, count);
  switch (opened) {
    case trivia::QueueOpen::Ready:
    case trivia::QueueOpen::Started:
      break;
    case trivia::QueueOpen::Foreign:
      // Undelivered reports about a DIFFERENT pack. They are kept exactly as
      // filed and sent under their own header; nothing new is queued until they
      // go, because re-labelling them would file them against questions they
      // were never about.
      LOG_INF("TRIVIA", "%u report(s) still pending for pack %s", static_cast<unsigned>(reports_.pending()),
              reports_.packId());
      break;
    case trivia::QueueOpen::Unusable:
      LOG_ERR("TRIVIA", "%s is not a readable report queue", kReportsPath);
      break;
  }
}

// One line for the SETTINGS row, saying what the card holds. Written here
// rather than in the screen because only the activity knows the pack.
void TriviaActivity::describePack(char* out, const size_t capacity) const {
  if (!pack_.isOpen()) {
    std::snprintf(out, capacity, "%s", "NO PACK ON THIS CARD YET");
    return;
  }
  if (!meta_.valid) {
    // Said plainly rather than hidden: an unknown build is why reports are not
    // being queued, and a player who is told nothing would report into a void.
    if (pack_.count() == 1) {
      std::snprintf(out, capacity, "1 QUESTION. BUILD UNKNOWN UNTIL YOU SYNC");
    } else {
      std::snprintf(out, capacity, "%u QUESTIONS. BUILD UNKNOWN UNTIL YOU SYNC", static_cast<unsigned>(pack_.count()));
    }
    return;
  }
  // Singular spelled out, like questionCount() in TriviaScreens.cpp -- whose own
  // comment says the one-question seed pack is exactly the case that exposes
  // this, and which is the screenshot this line was caught in.
  if (pack_.count() == 1) {
    std::snprintf(out, capacity, "1 QUESTION, BUILD %s", meta_.id);
  } else {
    std::snprintf(out, capacity, "%u QUESTIONS, BUILD %s", static_cast<unsigned>(pack_.count()), meta_.id);
  }
}

// Fills the WHY? list, skipping the two rows that cannot apply. Returns how
// many rows were written.
int TriviaActivity::reasonRows(triviaui::ReasonModel& model) const {
  const bool solo = view_ == View::Solo || flagReturn_ == View::Solo;
  const bool usHidden = SETTINGS.triviaShowUsCentric == 0;
  int count = 0;
  for (const ReasonRow& row : kReasonRows) {
    if (count >= triviaui::ReasonModel::kMax) break;
    if (row.soloOnly && !solo) continue;
    if (row.usOnly && !usHidden) continue;
    model.label[count] = row.label;
    model.value[count] = static_cast<int>(row.reason);
    ++count;
  }
  model.count = count;
  return count;
}

// Whether the open queue is about the pack currently on screen.
//
// EVERY write to the queue must ask this, not just the one that files a report.
// Two states put an open queue against a different pack: QueueOpen::Foreign,
// and a pack replaced under a live activity, which clears meta_ while reports_
// stays open. In either, an index means a different question on each side --
// so UNDO would tombstone a stranger's report, the reason picker would
// re-label one, and SHOW THEM ALL AGAIN would wipe every colliding entry in a
// single tap. All three skipped this check until the cold review found them.
bool TriviaActivity::queueMatchesPack() const {
  return reports_.isOpen() && meta_.valid && std::strcmp(reports_.packId(), meta_.id) == 0;
}

// The FLAGGED bit: the question is hidden on this device. Nothing is queued to
// send anywhere.
void TriviaActivity::fileReport(const uint32_t index, const trivia::Reason /*reason*/) {
  state_.setFlag(index, trivia::kFlagged);
}

namespace {

int loadDifficulty() {
  HalFile f = Storage.open(kPrefsPath, O_RDONLY);
  if (!f.isOpen() || f.size() < 1) return 0;
  uint8_t b = 0;
  if (f.read(&b, 1) != 1) return 0;
  // A file written by a future build, or a corrupt byte, must not select a
  // difficulty that filters every question out of the pack.
  return (b <= trivia::kDifficulties) ? static_cast<int>(b) : 0;
}

void saveDifficulty(const int difficulty) {
  HalFile f;
  if (!Storage.openFileForWrite("TRIVIA", kPrefsPath, f)) return;
  const uint8_t b = static_cast<uint8_t>(difficulty);
  f.write(&b, 1);
}

}  // namespace

void TriviaActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);

  rng_.seed(static_cast<uint32_t>(millis()) | 1u);
  difficulty_ = loadDifficulty();

  if (openPack()) {
    view_ = View::Menu;
    LOG_INF("TRIVIA", "Pack open: %u questions", static_cast<unsigned>(pack_.count()));
  } else {
    showNotice("NO QUESTIONS",
               "No question pack on this card yet. GET fetches about 1,000 from Open Trivia DB over WiFi. "
               "Or copy your own pack.dat into /trivia.",
               "GET QUESTIONS", triviaui::ActionGetPack);
  }

  flashOnNextPaint_ = true;
  requestUpdate();
}

void TriviaActivity::onExit() {
  g_packFile.close();
  // The queue's handle outlives the activity otherwise, which matters for
  // prepareForDeepSleep as much as for reopening the app.
  g_reportFile.close();
  g_stateFile.close();
  Activity::onExit();
}

void TriviaActivity::showNotice(const char* headline, const char* body, const char* actionLabel,
                                const freeink::ui::ActionId action) {
  std::snprintf(noticeHead_, sizeof(noticeHead_), "%s", headline);
  // Guarded because the natural call is the dangerous one: reading the current
  // body, deciding to keep it, and passing it straight back makes this an
  // snprintf of a buffer onto itself, which is undefined behaviour for
  // overlapping copies. Aliasing means "leave it as it is", so skipping is
  // also the right answer semantically, not merely the safe one.
  if (body != noticeBody_) {
    std::snprintf(noticeBody_, sizeof(noticeBody_), "%s", body);
  }
  noticeAction_ = actionLabel;
  noticeActionId_ = action;
  // Cleared on EVERY notice, so the extra row cannot survive onto a screen that
  // did not ask for it. A caller that wants WHY?/UNDO sets them AFTER this
  // call; anything else gets a notice with one button, as before.
  noticeSecond_ = nullptr;
  noticeSecondId_ = 0;
  noticeThird_ = nullptr;
  noticeThirdId_ = 0;
  view_ = View::Notice;
  interactionsReady_ = false;
  flashOnNextPaint_ = true;
  requestUpdate();
}

// One asset, to a .part name, renamed only once it is whole -- so a torn
// download can never masquerade as a corrupt pack. The app simply finds no
// pack, exactly as before the attempt.
//
// Synchronous: loop() is blocked but the render task is not, so progress paints
// through requestUpdateAndWait(). The input pump in the progress callback is
// the sanctioned exception to the one-pump rule -- nothing else pumps while
// this blocks, and without it Back could not cancel a multi-minute download.
void TriviaActivity::onWifiChosen(const bool connected) {
  if (!connected) {
    // Cancelling the picker is a decision, not a failure: say what did not
    // happen and leave the button that starts it again.
    showNotice("NO WIFI", "The pack needs WiFi to download. The card is unchanged.", "TRY AGAIN",
               triviaui::ActionGetPack);
    return;
  }
  // Queued rather than run here: the download blocks for minutes, and this is
  // the result handler of the activity that is still unwinding.
  downloadQueued_ = true;
}

void TriviaActivity::runPackDownload() {
  // exists() first, because SdFat's mkdir returns FALSE for a directory that
  // is already there. Treating that as failure meant the second attempt at a
  // download could never succeed: the first one creates /trivia, and every run
  // after it reports NO ROOM on a card with gigabytes free.
  //
  // Found on hardware and invisible in the simulator, whose SD is an ordinary
  // host directory where mkdir on an existing path succeeds. Every other
  // caller in this fork already does it this way -- StudyActivity, ScreenshotUtil,
  // BookmarkFile -- and this was the one that invented its own.
  if (!Storage.exists(kDir) && !Storage.mkdir(kDir)) {
    showNotice("NO ROOM", "Could not create /trivia on the card. Is the card in, and writable?", "TRY AGAIN",
               triviaui::ActionGetPack);
    return;
  }

  // Ask the card how much room is left BEFORE writing ~6MB to it, because this
  // app is not the only thing on the card. A card filled by a trivia pack is a
  // card where Study's review log cannot be written, and that failure loses
  // answers rather than refusing -- the cost of overfilling lands on a different
  // app, silently, later.
  //
  // The decision itself lives in TriviaCore so it can be tested: this file
  // includes WiFi.h and cannot be built on the host at all.
  uint64_t freeNow = 0;
  const bool queryOk = Storage.freeBytes(freeNow);
  switch (trivia::roomFor(queryOk, freeNow, trivia::kPackFreeFloorBytes)) {
    case trivia::Room::Unknown:
      // NOT the same screen as NO ROOM: freeBytes() returns false for "could not
      // answer" and never for "full". Saying the card is full when we do not know
      // that would be the same conflation the HAL call exists to prevent.
      // The body must describe what the BUTTON does. The first version said the
      // card "may need re-seating" beside a button marked TRY AGAIN: the
      // instruction and the only available action were about different things,
      // and it sent people to fiddle with hardware for a fault that is usually
      // transient. Not asserting anything about the physical slot, which this
      // code cannot know and nobody has checked.
      showNotice("CAN'T TELL",
                 "The card did not answer when asked how much room is left, so nothing was written. "
                 "Trying again usually works.",
                 "TRY AGAIN", triviaui::ActionGetPack);
      return;
    case trivia::Room::TooSmall: {
      // Local buffer: showNotice snprintf()s body INTO noticeBody_, so passing
      // noticeBody_ as the body argument would be an overlapping self-copy.
      char body[160];
      // Says what would make the retry succeed. Reporting both numbers and then
      // offering only TRY AGAIN told the user they were stuck while implying
      // the button might help; it is the only action on screen, so the sentence
      // has to name the thing that makes it work.
      std::snprintf(body, sizeof(body),
                    "The questions need about %u MB free and the card has %u MB. "
                    "Delete something from the card, then try again. Nothing was written.",
                    static_cast<unsigned>(trivia::kPackFreeFloorBytes >> 20), static_cast<unsigned>(freeNow >> 20));
      showNotice("NO ROOM", body, "TRY AGAIN", triviaui::ActionGetPack);
      return;
    }
    case trivia::Room::Ok:
      break;
  }

  const std::string source = packSource();
  if (source.empty()) {
    runOpenTdb();
    return;
  }

  g_packFile.close();
  g_stateFile.close();
  downloadCancel_ = false;

  size_t lastPainted = 0;
  const auto progress = [this, &lastPainted](const size_t got, const size_t total) {
    // Every ~1MB: each paint is an e-ink refresh, and finer steps would spend
    // more time refreshing than downloading.
    if (got - lastPainted >= 1024u * 1024u || (total > 0 && got == total)) {
      lastPainted = got;
      if (total > 0) {
        std::snprintf(noticeBody_, sizeof(noticeBody_), "Fetching the questions: %u of %u MB. Back stops it.",
                      static_cast<unsigned>(got >> 20), static_cast<unsigned>(total >> 20));
      } else {
        std::snprintf(noticeBody_, sizeof(noticeBody_), "Fetching the questions: %u MB so far. Back stops it.",
                      static_cast<unsigned>(got >> 20));
      }
      requestUpdateAndWait();
    }
    mappedInput.update();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) downloadCancel_ = true;
    if (mappedInput.wasHomeGesture()) downloadCancel_ = true;
  };

  std::snprintf(noticeHead_, sizeof(noticeHead_), "%s", "FETCHING");
  std::snprintf(noticeBody_, sizeof(noticeBody_), "%s", "Starting. Back stops it.");
  noticeAction_ = nullptr;
  requestUpdateAndWait();

  const auto err = HttpDownloader::downloadToFile(source + "pack.dat", kPartPath, progress, &downloadCancel_);
  if (err != HttpDownloader::OK) {
    Storage.remove(kPartPath);
    // Every one of these offers TRY AGAIN. A screen that reports a failure and
    // gives you nothing to press is a dead end -- the user's only way out is to
    // leave the app, and nothing on screen says so. Get Books shipped exactly
    // that and Mario found it on the device.
    if (err == HttpDownloader::ABORTED) {
      showNotice("STOPPED", "Download stopped. Nothing was kept.", "TRY AGAIN", triviaui::ActionGetPack);
    } else if (err == HttpDownloader::FILE_ERROR) {
      showNotice("CARD TROUBLE", "The card would not take the file. Nothing was kept.", "TRY AGAIN",
                 triviaui::ActionGetPack);
    } else {
      showNotice("NO ANSWER", "The download did not answer. The card is unchanged.", "TRY AGAIN",
                 triviaui::ActionGetPack);
    }
    return;
  }

  Storage.remove(kPackPath);  // a half pack from an earlier era must not block the rename
  if (!Storage.rename(kPartPath, kPackPath)) {
    showNotice("CARD TROUBLE", "Downloaded, but the card refused the final rename.", "TRY AGAIN",
               triviaui::ActionGetPack);
    return;
  }

  // The state file describes the OLD pack. openPack rewrites it when the
  // question count no longer matches, which loses which questions have been
  // seen -- the right trade against reading a stale byte for a question it
  // does not describe.
  if (!openPack()) {
    showNotice("BAD PACK", "Downloaded, but the pack did not open.", "TRY AGAIN", triviaui::ActionGetPack);
    return;
  }
  // The manifest, in the same breath as the pack. Without it the card holds a
  // pack whose build it cannot name, which switches reporting off entirely --
  // and the natural moment to learn the id is the moment the bytes arrive.
  // A failure here is not a failed download: the pack is good, only the id is
  // unknown, and the next SYNC will settle it.
  if (!adoptManifest(fetchManifest())) {
    LOG_INF("TRIVIA", "Pack downloaded but its build is unknown; SYNC will settle it");
  }
  describePack(packLine_, sizeof(packLine_));

  char body[96];
  std::snprintf(body, sizeof(body), "%u questions on the card. Ready when you are.",
                static_cast<unsigned>(pack_.count()));
  showNotice("READY", body, "PLAY", triviaui::ActionMenuRow);
  selected_ = -1;
}

// Open Trivia DB, built into a pack on the card. Twenty requests of fifty
// multiple-choice questions, about a thousand, five seconds apart because the
// service allows one request per five seconds from an address. A session
// token keeps the batches from repeating each other. What arrived is kept even
// when Back stops it part way, so a stop is never a loss.
void TriviaActivity::runOpenTdb() {
  g_packFile.close();
  g_stateFile.close();
  downloadCancel_ = false;
  std::snprintf(noticeHead_, sizeof(noticeHead_), "%s", "FETCHING");
  std::snprintf(noticeBody_, sizeof(noticeBody_), "%s", "Asking Open Trivia DB. Back stops it.");
  noticeAction_ = nullptr;
  requestUpdateAndWait();

  const auto watchBack = [this]() {
    mappedInput.update();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
      downloadCancel_ = true;
    }
  };

  std::string token;
  {
    std::string text;
    if (HttpDownloader::fetchUrl("https://opentdb.com/api_token.php?command=request", text)) {
      JsonDocument doc;
      if (!deserializeJson(doc, text) && (doc["response_code"] | -1) == 0) token = doc["token"] | "";
    }
  }

  constexpr int kBatches = 20;
  std::vector<trivia::NewQuestion> questions;
  questions.reserve(kBatches * 50);
  int misses = 0;
  bool first = true;
  for (int batch = 0; batch < kBatches && !downloadCancel_ && misses < 4;) {
    if (!first || !token.empty()) {
      const unsigned long until = millis() + 5200;
      while (millis() < until && !downloadCancel_) {
        watchBack();
        delay(50);
      }
      if (downloadCancel_) break;
    }
    first = false;
    std::string url = "https://opentdb.com/api.php?amount=50&type=multiple&encode=url3986";
    if (!token.empty()) url += "&token=" + token;
    std::string text;
    if (!HttpDownloader::fetchUrl(url, text)) {
      ++misses;
      continue;
    }
    JsonDocument doc;
    if (deserializeJson(doc, text)) {
      ++misses;
      continue;
    }
    const int code = doc["response_code"] | -1;
    if (code == 1 || code == 4) break;  // nothing left that this token has not seen
    if (code != 0) {                    // 5 is "too fast": the wait above covers it next time
      ++misses;
      continue;
    }
    for (JsonObject r : doc["results"].as<JsonArray>()) {
      trivia::NewQuestion q;
      q.clue = utf8FoldTypography(trivia::percentDecode(r["question"] | ""));
      q.answer = utf8FoldTypography(trivia::percentDecode(r["correct_answer"] | ""));
      for (JsonVariant wrong : r["incorrect_answers"].as<JsonArray>()) {
        q.wrong.push_back(
            utf8FoldTypography(trivia::percentDecode(wrong.as<const char*>() ? wrong.as<const char*>() : "")));
      }
      q.level = trivia::openTdbLevel(trivia::percentDecode(r["difficulty"] | ""));
      if (!q.clue.empty() && !q.answer.empty() && q.wrong.size() == 3) questions.push_back(std::move(q));
    }
    ++batch;
    std::snprintf(noticeBody_, sizeof(noticeBody_), "%u questions so far. Back stops it and keeps them.",
                  static_cast<unsigned>(questions.size()));
    requestUpdateAndWait();
    watchBack();
  }

  if (questions.empty()) {
    if (downloadCancel_) {
      showNotice("STOPPED", "Stopped before any questions arrived. The card is unchanged.", "TRY AGAIN",
                 triviaui::ActionGetPack);
    } else {
      showNotice("NO ANSWER", "Open Trivia DB did not answer. The card is unchanged.", "TRY AGAIN",
                 triviaui::ActionGetPack);
    }
    return;
  }

  int skipped = 0;
  const std::string bytes = trivia::buildPackBytes(questions, &skipped);
  std::vector<trivia::NewQuestion>().swap(questions);
  if (skipped > 0) LOG_INF("TRIVIA", "%d question(s) too long for a record, left out", skipped);
  HalFile out;
  if (bytes.empty() || !Storage.openFileForWrite("TRIVIA", kPartPath, out)) {
    showNotice("CARD TROUBLE", "The card would not take the questions. Nothing was kept.", "TRY AGAIN",
               triviaui::ActionGetPack);
    return;
  }
  const bool wrote = out.write(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()) == bytes.size();
  out.close();
  Storage.remove(kPackPath);
  if (!wrote || !Storage.rename(kPartPath, kPackPath)) {
    Storage.remove(kPartPath);
    showNotice("CARD TROUBLE", "The card would not take the questions. Nothing was kept.", "TRY AGAIN",
               triviaui::ActionGetPack);
    return;
  }
  // A built pack has no published build to name.
  Storage.remove(kMetaPath);
  if (!openPack()) {
    showNotice("BAD PACK", "The questions were written but did not open.", "TRY AGAIN", triviaui::ActionGetPack);
    return;
  }
  describePack(packLine_, sizeof(packLine_));
  char body[96];
  std::snprintf(body, sizeof(body), "%u questions from Open Trivia DB on the card.",
                static_cast<unsigned>(pack_.count()));
  showNotice("READY", body, "PLAY", triviaui::ActionMenuRow);
  selected_ = -1;
}

trivia::PackManifest TriviaActivity::fetchManifest() {
  const std::string source = packSource();
  if (source.empty()) return trivia::PackManifest{};
  std::string text;
  if (!HttpDownloader::fetchUrl(source + "pack.json", text)) return trivia::PackManifest{};
  return trivia::parseManifest(text.c_str(), text.size());
}

// The only thing that writes pack.meta. Without it the card never learns which
// build it holds, so no report is ever queued, SYNC can never say "up to date",
// and the whole feature is inert -- which is what shipped until this existed.
bool TriviaActivity::adoptManifest(const trivia::PackManifest& published) {
  if (!published.valid || !pack_.isOpen()) return false;
  // The manifest must describe THIS pack. Both facts are free to check and
  // adopting an id without checking is the hand-copy failure with extra steps:
  // the card would name a build it does not hold and every report would resolve
  // through the wrong index map.
  if (published.count != pack_.count() || published.bytes != g_packSource.size()) {
    LOG_INF("TRIVIA", "Manifest describes %u questions / %u bytes; this card has %u / %u",
            static_cast<unsigned>(published.count), static_cast<unsigned>(published.bytes),
            static_cast<unsigned>(pack_.count()), static_cast<unsigned>(g_packSource.size()));
    return false;
  }

  char text[128] = {};
  const size_t n = trivia::formatMeta(text, sizeof(text), published.id, published.count, published.bytes);
  if (n == 0) return false;
  HalFile out;
  if (!Storage.openFileForWrite("TRIVIA", kMetaPath, out)) {
    LOG_ERR("TRIVIA", "Cannot write %s", kMetaPath);
    return false;
  }
  const bool wrote = out.write(reinterpret_cast<const uint8_t*>(text), n) == n;
  out.flush();
  out.close();
  if (!wrote) return false;

  // Re-read it the same way any other launch would, so a meta this device
  // cannot read back is caught here rather than on the next open.
  openReports(pack_.count(), g_packSource.size());
  LOG_INF("TRIVIA", "Pack build is %s", published.id);
  return meta_.valid;
}

// A delivered queue is dropped rather than carried. count_ comes from the
// file's SIZE and the file can never shrink, so without this the 64-entry cap
// is reached once per CARD and never released: every later report is silently
// dropped, for every pack, forever, with nothing on screen saying so.
void TriviaActivity::compactReports() {
  if (!reports_.isOpen() || reports_.pending() > 0) return;
  g_reportFile.close();
  if (!Storage.remove(kReportsPath)) {
    LOG_ERR("TRIVIA", "Could not drop the delivered queue at %s", kReportsPath);
  }
  if (meta_.valid) openReports(pack_.count(), g_packSource.size());
}

// SYNC: ask what is published. The busy screen is painted BEFORE the work, one
// loop pass earlier, so the panel is never blank while the radio is up.
void TriviaActivity::runSync() {
  if (packSource().empty()) {
    showNotice("NO SOURCE",
               "No pack source is set. Name a web folder with pack.dat in /trivia/source.txt, or get fresh "
               "questions from Open Trivia DB.",
               "GET QUESTIONS", triviaui::ActionGetPack);
    return;
  }
  showNotice("SYNCING", "Checking for a newer pack.", nullptr, 0);
  requestUpdateAndWait();

  const trivia::PackManifest published = fetchManifest();
  // If this card does not know its build yet, and the published manifest
  // describes exactly the pack it holds, that IS the answer -- adopt it. This
  // is how "I do not know which build I hold" resolves without a download, and
  // it is what turns reporting on for a card that already had a pack.
  if (!meta_.valid && adoptManifest(published)) {
    LOG_INF("TRIVIA", "Adopted the published build for the pack already on the card");
  }

  char body[192];
  switch (trivia::compare(meta_, published)) {
    case trivia::Freshness::Current:
      std::snprintf(body, sizeof(body), "You have the newest questions.");
      showNotice("UP TO DATE", body, "BACK", triviaui::ActionCloseSettings);
      break;
    case trivia::Freshness::Newer:
      // Says what it will cost BEFORE spending it. A sync that only spins is
      // what card #253 calls honest and useless, and this pack is minutes over
      // WiFi -- the size is the whole reason a player would rather not.
      std::snprintf(body, sizeof(body), "A newer pack is ready: %u questions, %u MB. This takes a few minutes.",
                    static_cast<unsigned>(published.count), static_cast<unsigned>(published.bytes / 1000000u));
      showNotice("NEWER PACK", body, "GET IT", triviaui::ActionGetPack);
      break;
    case trivia::Freshness::Unknown:
      // NOT "a newer pack is ready", which is a claim the device cannot make.
      // Unknown means adoptManifest refused: the published pack is a different
      // size from the one on this card, so it IS different -- but this card's
      // own build is still unidentified, and saying so is the only honest line.
      // Sharing the Newer arm made SYNC offer a download that changed nothing
      // and left the build unknown afterwards, forever.
      std::snprintf(body, sizeof(body),
                    "This card holds %u questions and a different pack is published. Fetching it will settle it.",
                    static_cast<unsigned>(pack_.count()));
      showNotice("DIFFERENT PACK", body, "GET IT", triviaui::ActionGetPack);
      break;
    case trivia::Freshness::NoManifest:
      std::snprintf(body, sizeof(body), "Could not check for a newer pack.");
      showNotice("NOT CHECKED", body, "BACK", triviaui::ActionCloseSettings);
      break;
  }
  requestUpdate();
}

void TriviaActivity::go(const View next) {
  view_ = next;
  interactionsReady_ = false;
  flashOnNextPaint_ = true;  // a mode change is a page turn, so spend the flash
  requestUpdate();
}

void TriviaActivity::deal() {
  const bool solo = view_ == View::Solo;
  revealed_ = false;
  chosen_ = -1;
  haveQuestion_ = false;

  uint32_t index = 0;
  // US-centric questions are hidden unless the player opted in from Settings.
  const bool allowUsCentric = SETTINGS.triviaShowUsCentric != 0;
  if (!chooser_.next(index, solo, difficulty_, allowUsCentric)) {
    LOG_ERR("TRIVIA", "No question available (difficulty %d, solo %d, us %d)", difficulty_, solo ? 1 : 0,
            allowUsCentric ? 1 : 0);
    return;
  }
  if (!pack_.read(index, question_)) {
    LOG_ERR("TRIVIA", "Unreadable record %u", static_cast<unsigned>(index));
    return;
  }
  current_ = index;
  haveQuestion_ = true;
  state_.setFlag(index, trivia::kSeen);
  if (solo) trivia::buildChoices(question_, rng_, choices_);
  requestUpdate();
}

void TriviaActivity::routeAction(const int action, const int value) {
  switch (action) {
    case triviaui::ActionGetPack:
      // The radio first. Entering the TLS stack with WiFi never started is not
      // a failed download, it is a panic: the socket layer takes a mutex that
      // does not exist yet and FreeRTOS asserts on the null handle
      // (xQueueSemaphoreTake, queue.c:1709). The notice this button sits under
      // has always said "connect to WiFi and fetch one"; nothing did.
      WiFi.mode(WIFI_STA);
      startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                             [this](const ActivityResult& result) { onWifiChosen(!result.isCancelled); });
      break;
    case triviaui::ActionMenuRow:
      if (view_ == View::Notice) {  // the READY notice's PLAY button
        go(View::Menu);
        break;
      }
      selected_ = value;
      // Switched on the row rather than on "0, 1, or anything else". The old
      // trailing else cycled the difficulty for every value that was not 0 or
      // 1, so the SETTINGS row added beside DIFFICULTY would silently have been
      // a second difficulty control.
      //
      // And NO `default:`. A default that breaks is the same silence in a new
      // coat: the next row added to MenuRow would compile and do nothing. With
      // every enumerator listed, -Wswitch makes it a build failure instead, and
      // this tree is built -Wall -Wextra -Werror. Count is named for that
      // reason alone; it is not a row.
      switch (static_cast<triviaui::MenuRow>(value)) {
        case triviaui::MenuRow::Quizmaster:
          go(View::Quizmaster);
          deal();
          break;
        case triviaui::MenuRow::Solo:
          score_.reset();
          go(View::Solo);
          deal();
          break;
        case triviaui::MenuRow::Difficulty:
          // Stays on the front door: a per-session mood, not a preference.
          difficulty_ = (difficulty_ + 1) % (trivia::kDifficulties + 1);
          saveDifficulty(difficulty_);
          requestUpdate();
          break;
        case triviaui::MenuRow::Settings:
          // Rendered once here rather than on every paint: the pack does not
          // change while the screen is up, and building it per paint would put
          // an snprintf in the render path for a line that never moves.
          describePack(packLine_, sizeof(packLine_));
          go(View::Settings);
          break;
        case triviaui::MenuRow::Count:
          break;
      }
      break;
    case triviaui::ActionSettingsRow:
      switch (static_cast<triviaui::SettingRow>(value)) {
        case triviaui::SettingRow::UsCentric:
          // Written straight back through the settings object that owns it.
          // The value and its stored key "triviaShowUsCentric" did not move
          // when the UI did (card #311): a device that already has this saved
          // keeps what its owner chose, and the web settings API keeps working.
          SETTINGS.triviaShowUsCentric = SETTINGS.triviaShowUsCentric ? 0 : 1;
          SETTINGS.saveToFile();
          break;
        case triviaui::SettingRow::Sync:
          // The radio first, exactly as ActionGetPack does. Entering the TLS
          // stack with WiFi never started is a panic rather than a failure --
          // the socket layer takes a mutex that does not exist yet.
          WiFi.mode(WIFI_STA);
          startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                                 [this](const ActivityResult& result) {
                                   if (result.isCancelled) return;
                                   // Queued rather than run here: the sync
                                   // blocks for a long time and pumps input
                                   // itself, which must not happen while an
                                   // action is still being routed.
                                   syncQueued_ = true;
                                   requestUpdate();
                                 });
          return;
        case triviaui::SettingRow::Hidden:
          if (state_.flaggedCount() > 0) {
            // Shows every hidden question again, and withdraws the reports that
            // have not gone yet. A report already sent is a fact on the far end
            // and is NOT withdrawn: un-hiding here cannot reach into what was
            // already delivered, and pretending it could would leave the two
            // silently disagreeing.
            const bool ours = queueMatchesPack();
            uint32_t restored = 0;
            for (uint32_t i = 0; i < state_.count(); ++i) {
              if (!state_.flagged(i)) continue;
              state_.clearFlag(i, trivia::kFlagged);
              // Only when the queue is about THIS pack. Otherwise these indices
              // name different questions there, and un-hiding here would delete
              // a report about something else entirely.
              if (ours) reports_.withdraw(i);
              ++restored;
            }
            LOG_INF("TRIVIA", "Un-hid %u question(s)", static_cast<unsigned>(restored));
          }
          break;
        case triviaui::SettingRow::Count:
          break;
      }
      requestUpdate();
      break;
    case triviaui::ActionCloseSettings:
      go(View::Menu);
      break;
    case triviaui::ActionQuit: {
      // Quizmaster keeps no score -- it is a person reading to a room, and
      // score_ belongs to solo. Ending there returns to the menu rather than
      // reporting a total that was never counted, or worse, a stale one left
      // over from an earlier solo round.
      if (view_ == View::Quizmaster) {
        go(View::Menu);
        break;
      }
      // Ending the round IS the summary. The two findings -- "cannot leave the
      // quiz" and "no final score" -- were one omission: with no deliberate way
      // to stop, there was no moment at which a score could be shown, so the
      // only exit (the HOME key) also threw the result away.
      //
      // Reuses the notice machinery, whose ActionMenuRow already returns to the
      // menu from a Notice, rather than adding a fifth View for one screen.
      char body[160];
      if (score_.asked == 0) {
        std::snprintf(body, sizeof(body), "%s", "No questions answered, so nothing to score.");
      } else {
        std::snprintf(body, sizeof(body), "You got %d of %d.", score_.right, score_.asked);
      }
      showNotice("ROUND OVER", body, "BACK TO MENU", triviaui::ActionMenuRow);
      break;
    }
    case triviaui::ActionReveal:
      revealed_ = true;
      requestUpdate();
      break;
    case triviaui::ActionNext:
      // From the HIDDEN notice, put the mode back first: deal() reads view_ to
      // decide whether it needs a question with distractors.
      if (view_ == View::Notice) go(flagReturn_);
      deal();
      break;
    case triviaui::ActionOption:
      if (chosen_ < 0 && value >= 0 && value < trivia::kOptions) {
        chosen_ = value;
        score_.record(value == choices_.correct);
        requestUpdate();
      }
      break;
    case triviaui::ActionFlag:
      // The whole curation loop. One tap files it, with no reason: Mario's rule
      // on card #257 is that a report with no reason is still a report, and
      // demanding a category is how you get no reports. WHY? is the optional
      // second tap, on its own screen.
      if (haveQuestion_) {
        fileReport(current_, trivia::Reason::None);
        reasonIndex_ = current_;
        reasonIndexValid_ = true;
        LOG_INF("TRIVIA", "Flagged question %u (queued %u)", static_cast<unsigned>(current_),
                static_cast<unsigned>(reports_.pending()));
        // Say what happened. Before this the question simply changed, which is
        // exactly what NEXT does, so a cold tester could not tell the button
        // had any effect at all and stopped pressing it.
        flagReturn_ = view_;
        char body[160];
        std::snprintf(body, sizeof(body), "That question will not come back. %u hidden so far.",
                      static_cast<unsigned>(state_.flaggedCount()));
        showNotice("HIDDEN", body, "NEXT QUESTION", triviaui::ActionNext);
        // Both on their own row, so NEXT QUESTION keeps the rect and the centre
        // it has on every other notice.
        noticeSecond_ = "WHY?";
        noticeSecondId_ = triviaui::ActionWhy;
        noticeThird_ = "UNDO";
        noticeThirdId_ = triviaui::ActionUnhide;
      }
      break;

    case triviaui::ActionWhy:
      if (reasonIndexValid_) go(View::Reason);
      break;

    case triviaui::ActionReasonRow: {
      // The row carries the reason's WIRE value, never its position, so the
      // list can be reordered or a row hidden without changing what a report
      // means.
      if (reasonIndexValid_ && queueMatchesPack() && value > 0 && value < static_cast<int>(trivia::Reason::Count)) {
        reports_.setReason(reasonIndex_, static_cast<trivia::Reason>(value));
        LOG_INF("TRIVIA", "Reason %d on question %u", value, static_cast<unsigned>(reasonIndex_));
      }
      go(View::Notice);
      break;
    }

    case triviaui::ActionCloseReason:
      go(View::Notice);
      break;

    case triviaui::ActionUnhide:
      // The undo the HIDE button never had. Clears the bit AND withdraws the
      // queued report, so a mis-tap costs nothing on either side.
      if (reasonIndexValid_) {
        state_.clearFlag(reasonIndex_, trivia::kFlagged);
        if (queueMatchesPack()) reports_.withdraw(reasonIndex_);
        reasonIndexValid_ = false;
        LOG_INF("TRIVIA", "Un-hid question %u", static_cast<unsigned>(reasonIndex_));
        go(flagReturn_);
        deal();
      }
      break;
    default:
      break;
  }
}

void TriviaActivity::loop() {
  // Started from the action handler rather than inside it: the download blocks
  // for minutes and pumps input itself, which must not happen while an action
  // is still being routed.
  if (downloadQueued_) {
    downloadQueued_ = false;
    runPackDownload();
    return;
  }
  if (syncQueued_) {
    syncQueued_ = false;
    runSync();
    return;
  }

  // Back, which on this board is the left-edge swipe: wasBackGesture() is
  // folded into Button::Back, so this one read serves both the gesture and the
  // key on boards that have one. It has to be read HERE, before the early
  // return below -- the whole of card #250 is that this loop() returned on
  // "no tap" and a swipe is not a tap, so the gesture reached nothing and
  // Trivia was the one app in apps_local with no way back out of its front
  // door. The target per screen is trivia::backFrom(); see TriviaCore.h.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    switch (trivia::backFrom(view_, pack_.isOpen())) {
      case trivia::Back::LeaveApp:
        shelf::leave(renderer, mappedInput);
        return;
      case trivia::Back::EndRound:
        // The END button's own handler, not a copy of it.
        routeAction(triviaui::ActionQuit, 0);
        return;
      case trivia::Back::ToMenu:
        go(View::Menu);
        return;
      case trivia::Back::ToNotice:
        // The reason list is a modal over the HIDDEN notice, and the report is
        // already filed by the time it is on screen. Every way off it lands
        // back on that notice, so the round is never lost by backing out.
        go(View::Notice);
        return;
    }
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
  // Touch only, like the rest of this fork's games. The app never blocks the
  // loop, so it must not call mappedInput.update(): the shell already did.
  if (!input.touchReleased || !interactionsReady_) return;

  const fui::ActionEvent action = interactions_.route(input);
  routeAction(static_cast<int>(action.action), static_cast<int>(action.value));
}

void TriviaActivity::render(RenderLock&&) {
  renderer.clearScreen();

  // Faces per view, not per app. The clue is a page of prose and wants the
  // reading serif; the front door is a menu and must look like every other
  // menu in the fork, which is Jersey. proseMenuFaces exists for exactly this
  // shape -- a headline with a sentence under it -- because at the 20px UI cut
  // a sentence runs off the panel and is truncated with an ellipsis Jersey
  // does not carry, so the line simply stops. See ToyboxTheme.h.
  const bool prose = view_ == View::Quizmaster || view_ == View::Solo || view_ == View::Notice;
  fui::GfxRendererTarget target =
      toybox::makeTarget(renderer, prose ? toybox::readingChromeFaces() : toybox::proseMenuFaces());
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  switch (view_) {
    case View::Notice: {
      triviaui::NoticeModel model;
      model.headline = noticeHead_;
      model.body = noticeBody_;
      model.actionLabel = noticeAction_;
      model.action = noticeActionId_;
      model.secondLabel = noticeSecond_;
      model.secondAction = noticeSecondId_;
      model.thirdLabel = noticeThird_;
      model.thirdAction = noticeThirdId_;
      triviaui::buildNotice(screen, model);
      break;
    }
    case View::Menu: {
      triviaui::MenuModel model;
      model.selected = selected_;
      model.difficulty = difficulty_;
      model.packCount = pack_.count();
      model.seenCount = state_.seenCount();
      triviaui::buildMenu(screen, model);
      break;
    }
    case View::Reason: {
      triviaui::ReasonModel model;
      reasonRows(model);
      triviaui::buildReasons(screen, model);
      break;
    }
    case View::Settings: {
      triviaui::SettingsModel model;
      // Read straight from the settings object rather than mirrored into a
      // member, so there is one copy of this fact and no second one to drift.
      // It is NOT a defence against a concurrent web write: rendering here is
      // notification-driven and a write from the browser raises no
      // requestUpdate(), so this screen would show the old value until the next
      // tap either way.
      model.usCentric = SETTINGS.triviaShowUsCentric != 0;
      model.hidden = state_.flaggedCount();
      model.pending = reports_.isOpen() ? reports_.pending() : 0;
      model.packLine = packLine_;
      triviaui::buildSettings(screen, model);
      break;
    }
    case View::Quizmaster: {
      triviaui::QuestionModel model;
      if (haveQuestion_) {
        model.clue = question_.clue();
        model.difficulty = question_.difficulty();
        if (revealed_) model.answer = question_.answer();
      } else {
        model.clue = "No question available. Try another difficulty.";
      }
      triviaui::buildQuestion(screen, model);
      break;
    }
    case View::Solo: {
      triviaui::ChoiceModel model;
      model.asked = score_.asked;
      model.right = score_.right;
      model.chosen = chosen_;
      if (haveQuestion_) {
        model.clue = question_.clue();
        model.difficulty = question_.difficulty();
        model.correct = choices_.correct;
        for (int i = 0; i < trivia::kOptions; ++i) model.option[i] = choices_.option[i];
      } else {
        model.clue = "No multiple-choice question available at this difficulty.";
      }
      triviaui::buildChoice(screen, model);
      break;
    }
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Trivia");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(flashOnNextPaint_ ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
  flashOnNextPaint_ = false;
}
