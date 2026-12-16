#pragma once
// FORK CHANGE (CrossRetro): Wallpaper Finder. Shows a random e-ink wallpaper
// from a few free wallpaper sites; SAVE keeps it as a sleep screen in /sleep/,
// NEXT shows another. Which sites it asks is the SOURCES screen.
//
// Nothing runs until the app is opened: it asks for Wi-Fi, then for one site's
// list. Each list fetch keeps five links (WallFindCore's Picks), so NEXT tries
// the next of those before asking the site again. A picture is downloaded to
// /.crosspoint/wallfind/, turned into a 480x800 four-grey BMP by the same
// converters book covers use, and shown. SAVE copies that BMP into /sleep/,
// where the Custom sleep screen picks a random one each time the device sleeps.
//
// Leaving restarts the device, as Weather and the downloaders do, to give the
// Wi-Fi memory back.

#include <memory>

#include "../../activities/Activity.h"
#include "WallFindCore.h"

class WallFindActivity final : public Activity {
 public:
  WallFindActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Working || state == State::Wifi; }

 private:
  enum class State : uint8_t { Wifi, Working, Showing, Sources, Failed };

  void onWifi(bool connected);
  // Finds, downloads and converts the next picture. True when one is showing.
  bool findNext();
  bool refill(wallfind::Source s);
  bool resolveBackdrop(const char* pageUrl, char* out, size_t outSize);
  bool fetchPicture(const char* imageUrl);
  void save();
  void loadSettings();
  void saveSettings();
  void setStatus(const char* text);
  void showNext();

  void drawPicture();
  void drawBar();
  void drawSources();
  void drawMessage(const char* title, const char* line);
  // The title bar, with the back arrow the rest of the shelf wears when `back`.
  void drawTopBar(const char* title, bool back);
  void drawBackChevron(int x, int y, int size, bool black);

  State state = State::Wifi;
  State afterSources = State::Showing;  // where Back on SOURCES returns
  wallfind::Settings settings;
  wallfind::Picks picks[wallfind::kSourceCount];
  bool dead[wallfind::kSourceCount] = {};  // a site that failed this visit is not asked again
  wallfind::Rng rng;

  wallfind::Source shownSource = wallfind::Source::EinkWall;
  char shownLink[wallfind::kMaxUrl] = {};  // the link the shown picture is named from
  bool hasPicture = false;
  bool saved = false;
  bool leaveSoon = false;  // Wi-Fi declined: leave on the next loop pass, not inside its callback
  int sourceRow = 0;

  char status[64] = {};
  char note[64] = {};  // one line over the bar: SAVED, ALREADY SAVED, a failure
};
