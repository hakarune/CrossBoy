// FORK CHANGE (CrossRetro): the Bible reader's device layer. See
// BibleActivity.h.

#include "BibleActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <InflateStream.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace b = bible;

namespace {

constexpr char kPlacePath[] = "/.crosspoint/bible.txt";
// Where a SWORD library's mods.d and modules folders may be put. The first is
// the one the instructions name.
const char* const kRoots[] = {"/Bible", "/sword"};
constexpr size_t kMaxConfBytes = 64 * 1024;
constexpr size_t kInputBytes = 2048;
constexpr size_t kOutputBytes = 1024;

// The card and the decompressor, for BibleModule. Keeps the last file open,
// because a RawText chapter reads every verse with its own small read.
class DeviceIo final : public b::BibleIo {
 public:
  int readAt(const char* path, const uint32_t offset, uint8_t* out, const uint32_t length) override {
    if (!open(path)) return -1;
    if (!file.seekSet(offset)) return 0;
    uint32_t done = 0;
    while (done < length) {
      const int n = file.read(out + done, length - done);
      if (n <= 0) break;
      done += static_cast<uint32_t>(n);
    }
    return static_cast<int>(done);
  }

  bool inflate(const char* path, const uint32_t offset, const uint32_t length, const Sink sink,
               void* context) override {
    if (!open(path) || !file.seekSet(offset)) return false;
    auto input = makeUniqueNoThrow<uint8_t[]>(kInputBytes);
    auto output = makeUniqueNoThrow<uint8_t[]>(kOutputBytes);
    if (!input || !output) return false;
    Source source{&file, length, input.get()};
    InflateStream stream;
    if (!stream.init(true)) return false;
    stream.setZlibWrapped();
    stream.setFill(&fill, &source);
    for (;;) {
      size_t produced = 0;
      const InflateStream::Status status = stream.readAtMost(output.get(), kOutputBytes, &produced);
      if (status == InflateStream::Status::Error) return false;
      if (produced > 0 && !sink(context, output.get(), produced)) return true;
      if (status == InflateStream::Status::Done) return true;
    }
  }

 private:
  struct Source {
    HalFile* file;
    uint32_t remaining;
    uint8_t* buffer;
  };

  static size_t fill(void* context, const uint8_t** data) {
    auto* s = static_cast<Source*>(context);
    if (s->remaining == 0) return 0;
    const size_t want = s->remaining < kInputBytes ? s->remaining : kInputBytes;
    const int n = s->file->read(s->buffer, want);
    if (n <= 0) return 0;
    s->remaining -= static_cast<uint32_t>(n);
    *data = s->buffer;
    return static_cast<size_t>(n);
  }

  bool open(const char* path) {
    if (file && openPath == path) return true;
    if (file) file.close();
    openPath.clear();
    if (!Storage.openFileForRead("BIBLE", path, file)) return false;
    openPath = path;
    return true;
  }

  HalFile file;
  std::string openPath;
};

bool endsWithConf(const char* name) {
  const size_t n = std::strlen(name);
  if (n < 5) return false;
  const char* ext = name + n - 5;
  return (ext[0] == '.') && (ext[1] == 'c' || ext[1] == 'C') && (ext[2] == 'o' || ext[2] == 'O') &&
         (ext[3] == 'n' || ext[3] == 'N') && (ext[4] == 'f' || ext[4] == 'F');
}

}  // namespace

std::unique_ptr<Activity> BibleActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<BibleActivity>(renderer, mappedInput);
}

void BibleActivity::scanLibrary() {
  modules.clear();
  for (const char* root : kRoots) {
    const std::string modsDir = std::string(root) + "/mods.d";
    auto dir = Storage.open(modsDir.c_str());
    if (!dir || !dir.isDirectory()) continue;
    char name[128];
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      if (entry.isDirectory()) continue;
      entry.getName(name, sizeof(name));
      if (!endsWithConf(name)) continue;
      std::string text;
      if (!Storage.readFileToString("BIBLE", modsDir + "/" + name, kMaxConfBytes, text)) continue;
      Module module;
      if (!b::parseConf(text.c_str(), text.size(), module.conf)) continue;
      // Commentaries, dictionaries and maps are listed by other drivers; only
      // Bible texts belong on this shelf.
      if (module.conf.driver == b::Driver::Unsupported) continue;
      // The same module under both roots is listed once.
      bool seen = false;
      for (const Module& m : modules) seen = seen || m.conf.name == module.conf.name;
      if (seen) continue;
      module.folder = std::string(root) + "/" + module.conf.dataPath;
      if (module.folder.back() != '/') module.folder.push_back('/');
      module.problem = b::unsupportedReason(module.conf);
      if (module.problem == nullptr && !Storage.exists(module.folder.substr(0, module.folder.size() - 1).c_str())) {
        module.problem = "ITS modules FOLDER IS MISSING";
      }
      modules.push_back(std::move(module));
    }
  }
  std::sort(modules.begin(), modules.end(), [](const Module& a, const Module& c) { return a.conf.name < c.conf.name; });
  LOG_INF("BIBLE", "%u Bible modules on the card", static_cast<unsigned>(modules.size()));
}

void BibleActivity::loadPlace() {
  std::string text;
  if (!Storage.readFileToString("BIBLE", kPlacePath, 512, text)) return;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    if (line.rfind("module=", 0) == 0) savedModule = line.substr(7);
    int bk = 0;
    int ch = 0;
    int vs = 0;
    if (std::sscanf(line.c_str(), "place=%d %d %d", &bk, &ch, &vs) == 3) {
      b::Place p;
      p.book = static_cast<uint8_t>(bk);
      p.chapter = static_cast<uint8_t>(ch);
      p.verse = static_cast<uint8_t>(vs);
      if (b::valid(p)) place = p;
    }
  }
  while (!savedModule.empty() && (savedModule.back() == '\r' || savedModule.back() == ' ')) savedModule.pop_back();
}

void BibleActivity::savePlace() {
  if (!Storage.ensureDirectoryExists("/.crosspoint")) return;
  b::Place p = place;
  if (chapterOpen) {
    const int v = topVerse();
    if (v >= 1) p.verse = static_cast<uint8_t>(v);
  }
  const std::string name = current >= 0 ? modules[static_cast<size_t>(current)].conf.name : savedModule;
  char line[32];
  std::snprintf(line, sizeof(line), "place=%d %d %d\n", p.book, p.chapter, p.verse);
  const std::string text = "module=" + name + "\n" + line;
  Storage.writeFile(kPlacePath, String(text.c_str()));
}

void BibleActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  scanLibrary();
  loadPlace();
  view = bibleui::View::Library;
  // Straight back into the Bible and the place last read, if it is still here.
  for (size_t i = 0; i < modules.size(); ++i) {
    if (modules[i].conf.name == savedModule && modules[i].problem == nullptr) {
      openChapter(static_cast<int>(i), place, false);
      break;
    }
  }
  requestUpdate();
}

void BibleActivity::prepareForSleep() { savePlace(); }

void BibleActivity::onExit() {
  savePlace();
  Activity::onExit();
}

bool BibleActivity::openChapter(const int module, const b::Place& at, const bool atEnd) {
  if (module < 0 || module >= static_cast<int>(modules.size())) return false;
  const Module& m = modules[static_cast<size_t>(module)];
  if (m.problem != nullptr) {
    showNotice(m.conf.name.c_str(), m.problem);
    return false;
  }
  b::RawChapter raw;
  DeviceIo io;
  const b::LoadError error = b::loadChapter(io, m.conf, m.folder, at.book, at.chapter, raw);
  if (error != b::LoadError::None) {
    LOG_ERR("BIBLE", "%s %s %d: error %d", m.conf.name.c_str(), b::kBooks[at.book].osis, at.chapter,
            static_cast<int>(error));
    showNotice(m.conf.name.c_str(), error == b::LoadError::Missing
                                        ? "SOME OF THIS BIBLE'S FILES ARE MISSING FROM THE CARD. COPY ITS WHOLE "
                                          "FOLDER UNDER modules AGAIN."
                                        : "THIS CHAPTER COULD NOT BE READ. THE MODULE MAY BE DAMAGED.");
    return false;
  }
  b::ChapterDoc next = b::layoutChapter(raw, m.conf.markup, m.conf.encoding);
  {
    RenderLock lock;
    doc = std::move(next);
    if (doc.versesWithText == 0) doc.text = "THIS BIBLE DOES NOT HAVE THIS CHAPTER.";
    current = module;
    place = at;
    chapterOpen = true;
    topLine = 0;
    pendingVerse = atEnd ? 0 : at.verse;
    pendingLastPage = atEnd;
    verseLine.clear();
    view = bibleui::View::Reader;
  }
  requestUpdate();
  return true;
}

void BibleActivity::showNotice(const char* title, const char* text) {
  noticeTitle = title;
  noticeText = text;
  goTo(bibleui::View::Notice);
}

void BibleActivity::goTo(const bibleui::View next) {
  view = next;
  requestUpdate();
}

void BibleActivity::goBack() {
  switch (view) {
    case bibleui::View::Library:
      savePlace();
      shelf::leave(renderer, mappedInput);
      return;
    case bibleui::View::Reader:
    case bibleui::View::Notice:
      savePlace();
      goTo(bibleui::View::Library);
      return;
    case bibleui::View::Books:
      goTo(chapterOpen ? bibleui::View::Reader : bibleui::View::Library);
      return;
    case bibleui::View::Chapters:
      goTo(bibleui::View::Books);
      return;
    case bibleui::View::Verses:
      gridPage = 0;
      goTo(b::kBooks[browse.book].chapters == 1 ? bibleui::View::Books : bibleui::View::Chapters);
      return;
  }
}

int BibleActivity::topVerse() const {
  if (verseLine.empty()) return place.verse;
  int verse = 1;
  for (size_t v = 1; v < verseLine.size(); ++v) {
    if (verseLine[v] <= topLine) verse = static_cast<int>(v);
  }
  return verse;
}

void BibleActivity::pageNext() {
  if (!chapterOpen) return;
  if (topLine + visibleLines < lineCount) {
    topLine += visibleLines;
    place.verse = static_cast<uint8_t>(topVerse());
    requestUpdate();
    return;
  }
  b::Place next = place;
  if (b::nextChapter(next)) openChapter(current, next, false);
}

void BibleActivity::pagePrev() {
  if (!chapterOpen) return;
  if (topLine > 0) {
    topLine = topLine > visibleLines ? topLine - visibleLines : 0;
    place.verse = static_cast<uint8_t>(topVerse());
    requestUpdate();
    return;
  }
  b::Place previous = place;
  if (b::previousChapter(previous)) openChapter(current, previous, true);
}

void BibleActivity::tapModule(const int index) {
  if (index < 0 || index >= static_cast<int>(modules.size())) return;
  b::Place at = place;
  if (chapterOpen) at.verse = static_cast<uint8_t>(topVerse());
  // The same place in the Bible just picked.
  openChapter(index, at, false);
}

void BibleActivity::tapBook(const int book) {
  if (book < 0 || book >= b::kBookCount) return;
  browse.book = static_cast<uint8_t>(book);
  browse.chapter = 1;
  browse.verse = 0;  // none marked yet
  gridPage = 0;
  goTo(b::kBooks[book].chapters == 1 ? bibleui::View::Verses : bibleui::View::Chapters);
}

void BibleActivity::tapTile(const int value) {
  if (value < 0) return;
  switch (view) {
    case bibleui::View::Books:
      tapBook(value);
      return;
    case bibleui::View::Chapters:
      if (value >= 1 && value <= b::kBooks[browse.book].chapters) {
        browse.chapter = static_cast<uint8_t>(value);
        browse.verse = 0;
        gridPage = 0;
        goTo(bibleui::View::Verses);
      }
      return;
    case bibleui::View::Verses:
      if (value >= 1 && value <= b::versesIn(browse.book, browse.chapter) && current >= 0) {
        b::Place at = browse;
        at.verse = static_cast<uint8_t>(value);
        openChapter(current, at, false);
      }
      return;
    default:
      return;
  }
}

void BibleActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  if (view == bibleui::View::Reader) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
      pageNext();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
      pagePrev();
      return;
    }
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

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case bibleui::ActionBack:
      goBack();
      return;
    case bibleui::ActionModule:
      tapModule(event.value);
      return;
    case bibleui::ActionTestament:
      testament = event.value != 0 ? 1 : 0;
      requestUpdate();
      return;
    case bibleui::ActionGrid:
      tapTile(bibleui::tileAt(lastGrid, tapX, tapY));
      return;
    case bibleui::ActionPagePrev:
      pagePrev();
      return;
    case bibleui::ActionPageNext:
      pageNext();
      return;
    case bibleui::ActionGoTo:
      if (chapterOpen) place.verse = static_cast<uint8_t>(topVerse());
      browse = place;
      testament = b::testamentOf(place.book);
      goTo(bibleui::View::Books);
      return;
    case bibleui::ActionBibles:
      if (chapterOpen) place.verse = static_cast<uint8_t>(topVerse());
      savePlace();
      goTo(bibleui::View::Library);
      return;
    case bibleui::ActionGridPrev:
      if (view == bibleui::View::Library) {
        if (libraryPage > 0) --libraryPage;
      } else if (gridPage > 0) {
        --gridPage;
      }
      requestUpdate();
      return;
    case bibleui::ActionGridNext:
      if (view == bibleui::View::Library) {
        ++libraryPage;
      } else {
        ++gridPage;
      }
      requestUpdate();
      return;
    case bibleui::ActionNoticeOk:
      goTo(bibleui::View::Library);
      return;
    default:
      return;
  }
}

void BibleActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  const bool reading = view == bibleui::View::Reader;
  fui::GfxRendererTarget target =
      toybox::makeTarget(renderer, reading ? toybox::readingChromeFaces() : toybox::Faces{});
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  bibleui::Model model;
  model.view = view;
  model.place = view == bibleui::View::Reader ? place : browse;
  model.libraryPage = libraryPage;
  model.testament = testament;
  model.gridPage = gridPage;
  model.noticeTitle = noticeTitle.c_str();
  model.noticeText = noticeText.c_str();

  rows.clear();
  for (size_t i = 0; i < modules.size(); ++i) {
    bibleui::LibraryRow row;
    row.name = modules[i].conf.name.c_str();
    row.description = modules[i].conf.description.c_str();
    row.problem = modules[i].problem;
    row.current = static_cast<int>(i) == current;
    rows.push_back(row);
  }
  model.rows = rows.data();
  model.rowCount = static_cast<int>(rows.size());

  if (reading && chapterOpen) {
    const fui::Rect body = bibleui::readerBody(device);
    const fui::TextStyle style = bibleui::readerStyle();
    const int16_t lh = target.lineHeight(style.font);
    visibleLines = lh > 0 && body.height / lh > 0 ? static_cast<uint32_t>(body.height / lh) : 1;
    lineCount = wrap.lineCount(target, body.width, doc.text.c_str(), style);
    if (verseLine.empty() || verseLineWidth != body.width) {
      // One walk of the chapter: the line each verse starts on.
      verseLine.assign(doc.verseStart.size(), 0);
      verseLineWidth = body.width;
      size_t v = 1;
      fui::textAreaWalk(target, body.width, doc.text.c_str(), style,
                        [&](const uint32_t line, const fui::TextAreaLine& ln) {
                          while (v < doc.verseStart.size() && doc.verseStart[v] <= ln.start + ln.len) {
                            verseLine[v++] = line;
                          }
                        });
      while (v < doc.verseStart.size()) verseLine[v++] = lineCount > 0 ? lineCount - 1 : 0;
    }
    if (pendingVerse > 1 && pendingVerse < static_cast<int>(verseLine.size())) {
      topLine = verseLine[static_cast<size_t>(pendingVerse)];
    }
    if (pendingLastPage && lineCount > 0) topLine = ((lineCount - 1) / visibleLines) * visibleLines;
    pendingVerse = 0;
    pendingLastPage = false;
    if (topLine >= lineCount) topLine = lineCount > 0 ? lineCount - 1 : 0;

    model.moduleName = modules[static_cast<size_t>(current)].conf.name.c_str();
    model.text = doc.text.c_str();
    model.wrap = &wrap;
    model.topLine = topLine;
    b::Place probe = place;
    model.canPrev = topLine > 0 || b::previousChapter(probe);
    probe = place;
    model.canNext = topLine + visibleLines < lineCount || b::nextChapter(probe);
  }
  if (view == bibleui::View::Books || view == bibleui::View::Chapters || view == bibleui::View::Verses) {
    lastGrid = bibleui::gridFor(device, model);
  }
  bibleui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Bible");
  renderer.displayBuffer();
}
