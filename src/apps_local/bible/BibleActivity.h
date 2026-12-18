#pragma once

// FORK CHANGE (CrossRetro): the Bible reader. It reads SWORD Bible modules the
// player copies to the card (the mods.d and modules folders of a SWORD
// library, as the Bible Study app and others keep them) from /Bible/ or
// /sword/. Nothing is downloaded.
//
// BibleCanon is the shape of the Bible, BibleModule reads a module, BibleText
// turns its markup into plain text and BibleScreens draws; this is the device
// layer: the card, the decompressor, input and the saved place in
// /.crosspoint/bible.txt.

#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "../ui/ToyboxWrappedText.h"
#include "BibleCanon.h"
#include "BibleModule.h"
#include "BibleScreens.h"
#include "BibleText.h"

class BibleActivity final : public Activity {
 public:
  BibleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Bible", renderer, mappedInput) {}
  ~BibleActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Module {
    bible::Conf conf;
    std::string folder;  // the data folder, ending in '/'
    const char* problem = nullptr;
    const bible::Canon* canon = &bible::kjv();
  };

  // The versification of the Bible being read, or the KJV's before one is.
  const bible::Canon& canon() const {
    return current >= 0 ? *modules[static_cast<size_t>(current)].canon : bible::kjv();
  }

  void scanLibrary();
  void loadPlace();
  void savePlace();
  bool openChapter(int module, const bible::Place& wanted, bool atEnd);
  void showNotice(const char* title, const char* text);
  void goTo(bibleui::View next);
  void goBack();
  void pageNext();
  void pagePrev();
  void tapModule(int index);
  void tapBook(int book);
  void tapTile(int value);
  int topVerse() const;

  std::vector<Module> modules;
  std::vector<bibleui::LibraryRow> rows;
  int current = -1;  // the module being read
  std::string savedModule;
  bible::Place place;   // where the reader is
  bible::Place browse;  // where the book, chapter and verse grids are

  bibleui::View view = bibleui::View::Library;
  int libraryPage = 0;
  int testament = 0;
  int gridPage = 0;
  std::string noticeTitle;
  std::string noticeText;

  // The open chapter.
  bool chapterOpen = false;
  bible::ChapterDoc doc;
  toybox::WrappedText wrap;
  uint32_t topLine = 0;
  // Set when a chapter opens: go to this verse, or to the last page, at the
  // next paint, which is when the wrap can be measured.
  int pendingVerse = 0;
  bool pendingLastPage = false;
  // Measured at the last paint, for paging between paints.
  uint32_t lineCount = 0;
  uint32_t visibleLines = 1;
  // The line each verse starts on, measured once per chapter and width.
  std::vector<uint32_t> verseLine;
  int16_t verseLineWidth = 0;

  // The grid as last drawn, for telling which tile a tap landed on.
  bibleui::Grid lastGrid;

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
