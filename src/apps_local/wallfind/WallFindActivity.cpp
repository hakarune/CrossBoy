#include "WallFindActivity.h"

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <JpegToBmpConverter.h>
#include <Logging.h>
#include <Memory.h>
#include <PngToBmpConverter.h>
#include <WiFi.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "../../activities/network/WifiSelectionActivity.h"
#include "../../components/HeaderBackTapTarget.h"
#include "../Shelf.h"
#include "CrossPointSettings.h"
#include "DevMode.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"

namespace {

constexpr char kTag[] = "WALL";
constexpr char kDir[] = "/.crosspoint/wallfind";
constexpr char kPictureTmp[] = "/.crosspoint/wallfind/picture.tmp";
constexpr char kViewTmp[] = "/.crosspoint/wallfind/view.tmp";
constexpr char kViewBmp[] = "/.crosspoint/wallfind/view.bmp";
constexpr char kSettingsPath[] = "/.crosspoint/wallfind/sources.cfg";
constexpr char kSleepDir[] = "/sleep";
// The Custom sleep screen shows this one file instead of the folder when it is
// there; SAVE says so rather than leaving the reader wondering.
constexpr char kSleepRootBmp[] = "/sleep.bmp";

// Caps on what one fetch may pull. The largest list is E-InkWall's at about
// 360 KB; the largest picture seen was under 3 MB.
constexpr size_t kMaxListBytes = 2u * 1024u * 1024u;
constexpr size_t kMaxPageBytes = 1024u * 1024u;
constexpr size_t kMaxPictureBytes = 8u * 1024u * 1024u;
// Pictures tried per NEXT before giving up: a dead link, a WebP or a picture
// too large to decode costs one try, not the whole press.
constexpr int kTries = 8;

constexpr int kBarH = 92;
constexpr int kTopH = 64;  // the title bar on every screen but the picture
constexpr int kCells = 4;
constexpr int kRowH = 76;

bool tlsRoom() {
  return ESP.getFreeHeap() >= HttpDownloader::MIN_TLS_FREE_HEAP &&
         ESP.getMaxAllocHeap() >= HttpDownloader::MIN_TLS_MAX_ALLOC;
}

bool copyFile(const char* from, const char* to) {
  HalFile in, out;
  if (!Storage.openFileForRead(kTag, from, in)) return false;
  if (!Storage.openFileForWrite(kTag, to, out)) {
    in.close();
    return false;
  }
  auto buf = makeUniqueNoThrow<uint8_t[]>(4096);
  bool ok = static_cast<bool>(buf);
  while (ok) {
    const int n = in.read(buf.get(), 4096);
    if (n < 0) ok = false;
    if (n <= 0) break;
    if (out.write(buf.get(), static_cast<size_t>(n)) != static_cast<size_t>(n)) ok = false;
  }
  in.close();
  out.close();
  return ok;
}

}  // namespace

WallFindActivity::WallFindActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("WallFind", renderer, mappedInput) {}

std::unique_ptr<Activity> WallFindActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<WallFindActivity>(renderer, mappedInput);
}

void WallFindActivity::onEnter() {
  Activity::onEnter();
  rng.seed(esp_random());
  Storage.ensureDirectoryExists(kDir);
  loadSettings();
  std::snprintf(status, sizeof(status), "%s", "CONNECTING...");
  state = State::Wifi;
  requestUpdate();
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifi(!result.isCancelled); });
}

void WallFindActivity::onExit() {
  Activity::onExit();
  Storage.remove(kPictureTmp);
  Storage.remove(kViewTmp);
  Storage.remove(kViewBmp);
  // As Weather and the downloaders do: Wi-Fi leaves the heap fragmented, so the
  // way out is a restart to the home screen. Not when Developer Mode holds the radio.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void WallFindActivity::onWifi(const bool connected) {
  if (!connected) {
    RenderLock lock(*this);
    leaveSoon = true;
    state = State::Failed;
    return;
  }
  showNext();
}

// --- settings -------------------------------------------------------------------

void WallFindActivity::loadSettings() {
  settings = wallfind::Settings{};
  char text[256];
  const size_t n = Storage.readFileToBuffer(kSettingsPath, text, sizeof(text) - 1);
  if (n > 0) wallfind::parseSettings(text, n, settings);
}

void WallFindActivity::saveSettings() {
  char text[256];
  const size_t n = wallfind::formatSettings(settings, text, sizeof(text));
  HalFile out;
  if (n == 0 || !Storage.openFileForWrite(kTag, kSettingsPath, out)) return;
  out.write(reinterpret_cast<const uint8_t*>(text), n);
  out.close();
}

// --- finding a picture --------------------------------------------------------------

void WallFindActivity::setStatus(const char* text) {
  {
    RenderLock lock(*this);
    std::snprintf(status, sizeof(status), "%s", text);
    state = State::Working;
  }
  requestUpdateAndWait();
}

void WallFindActivity::showNext() {
  const bool found = findNext();
  {
    RenderLock lock(*this);
    state = found ? State::Showing : State::Failed;
  }
  requestUpdate();
}

bool WallFindActivity::findNext() {
  hasPicture = false;
  saved = false;
  note[0] = '\0';
  if (settings.enabledCount() == 0) {
    std::snprintf(note, sizeof(note), "%s", "Every source is off. Turn one on in SOURCES.");
    return false;
  }
  for (int attempt = 0; attempt < kTries; ++attempt) {
    wallfind::Source live[wallfind::kSourceCount];
    int liveCount = 0;
    for (int i = 0; i < wallfind::kSourceCount; ++i) {
      if (settings.enabled[i] && !dead[i]) live[liveCount++] = static_cast<wallfind::Source>(i);
    }
    if (liveCount == 0) break;
    const wallfind::Source s = live[rng.below(static_cast<uint32_t>(liveCount))];
    const int si = static_cast<int>(s);
    if (picks[si].count == 0 && !refill(s)) {
      LOG_ERR(kTag, "%s gave no pictures", wallfind::sourceTitle(s));
      dead[si] = true;
      continue;
    }
    char link[wallfind::kMaxUrl];
    if (!picks[si].take(link, sizeof(link), rng)) continue;
    char image[wallfind::kMaxUrl];
    if (s == wallfind::Source::ReaderBackdrop) {
      if (!resolveBackdrop(link, image, sizeof(image))) continue;
    } else {
      std::snprintf(image, sizeof(image), "%s", link);
    }
    char line[64];
    std::snprintf(line, sizeof(line), "GETTING A PICTURE FROM %s", wallfind::sourceHost(s));
    setStatus(line);
    if (!fetchPicture(image)) continue;
    shownSource = s;
    std::snprintf(shownLink, sizeof(shownLink), "%s", link);
    hasPicture = true;
    return true;
  }
  std::snprintf(note, sizeof(note), "%s", "No site gave a picture. Try again, or check SOURCES.");
  return false;
}

bool WallFindActivity::refill(const wallfind::Source s) {
  char line[64];
  std::snprintf(line, sizeof(line), "ASKING %s", wallfind::sourceHost(s));
  setStatus(line);
  if (!tlsRoom()) {
    LOG_ERR(kTag, "not enough memory for TLS");
    return false;
  }
  const int si = static_cast<int>(s);
  picks[si].clear();
  wallfind::Collector collector(s, picks[si], rng);
  if (!collector.ok()) return false;
  size_t total = 0;
  HttpDownloader::fetchUrl(wallfind::listUrl(s), [&](const uint8_t* data, const size_t len) {
    total += len;
    if (total > kMaxListBytes) return false;  // what came so far still counts
    collector.feed(reinterpret_cast<const char*>(data), len);
    return true;
  });
  LOG_INF(kTag, "%s: %u bytes, %d links, %d kept", wallfind::sourceTitle(s), static_cast<unsigned>(total),
          collector.offered(), picks[si].count);
  return picks[si].count > 0;
}

bool WallFindActivity::resolveBackdrop(const char* pageUrl, char* out, const size_t outSize) {
  if (!tlsRoom()) return false;
  wallfind::ImageLinkFinder finder;
  size_t total = 0;
  HttpDownloader::fetchUrl(pageUrl, [&](const uint8_t* data, const size_t len) {
    total += len;
    finder.feed(reinterpret_cast<const char*>(data), len);
    return !finder.found() && total <= kMaxPageBytes;  // stop reading once it is known
  });
  if (!finder.found()) return false;
  std::snprintf(out, outSize, "%s", finder.url());
  return true;
}

bool WallFindActivity::fetchPicture(const char* imageUrl) {
  if (!tlsRoom()) return false;
  Storage.remove(kPictureTmp);
  bool cancel = false;
  const auto result = HttpDownloader::downloadToFile(
      imageUrl, kPictureTmp,
      [&cancel](size_t done, size_t total) {
        if (done > kMaxPictureBytes || total > kMaxPictureBytes) cancel = true;
      },
      &cancel);
  if (result != HttpDownloader::OK) {
    LOG_ERR(kTag, "download failed (%d): %s", static_cast<int>(result), imageUrl);
    Storage.remove(kPictureTmp);
    return false;
  }

  HalFile in;
  if (!Storage.openFileForRead(kTag, kPictureTmp, in)) return false;
  uint8_t head[8] = {};
  const int got = in.read(head, sizeof(head));
  const wallfind::ImageKind kind = wallfind::sniff(head, got > 0 ? static_cast<size_t>(got) : 0);
  if (kind == wallfind::ImageKind::Unknown || !in.seek(0)) {
    LOG_ERR(kTag, "not a PNG or JPEG: %s", imageUrl);
    in.close();
    Storage.remove(kPictureTmp);
    return false;
  }
  HalFile out;
  if (!Storage.openFileForWrite(kTag, kViewTmp, out)) {
    in.close();
    Storage.remove(kPictureTmp);
    return false;
  }
  // Cropped to fill the screen, four greys, dithered: what a book cover gets.
  const bool ok = kind == wallfind::ImageKind::Jpeg ? JpegToBmpConverter::jpegFileToBmpStream(in, out, true)
                                                    : PngToBmpConverter::pngFileToBmpStream(in, out, true);
  in.close();
  out.close();
  Storage.remove(kPictureTmp);
  if (!ok || !Storage.replaceFile(kViewTmp, kViewBmp)) {
    LOG_ERR(kTag, "could not convert: %s", imageUrl);
    Storage.remove(kViewTmp);
    return false;
  }
  return true;
}

// --- saving -------------------------------------------------------------------------

void WallFindActivity::save() {
  if (!hasPicture || saved) return;
  char dest[96];
  if (!wallfind::saveName(shownSource, shownLink, dest, sizeof(dest))) {
    std::snprintf(note, sizeof(note), "%s", "Could not name the file.");
    return;
  }
  Storage.ensureDirectoryExists(kSleepDir);
  if (Storage.exists(dest)) {
    saved = true;
    std::snprintf(note, sizeof(note), "%s", "Already saved in /sleep/.");
    return;
  }
  char tmp[104];
  std::snprintf(tmp, sizeof(tmp), "%s.tmp", dest);
  if (!copyFile(kViewBmp, tmp) || !Storage.replaceFile(tmp, dest)) {
    Storage.remove(tmp);
    std::snprintf(note, sizeof(note), "%s", "Could not save it. Is the card full?");
    return;
  }
  saved = true;
  LOG_INF(kTag, "saved %s", dest);
  // The plain sleep screens show none of /sleep/; Custom shows a random one
  // each sleep. A sleep screen that already shows pictures is left as it is.
  const uint8_t mode = SETTINGS.sleepScreen;
  if (mode == CrossPointSettings::SLEEP_SCREEN_MODE::DARK || mode == CrossPointSettings::SLEEP_SCREEN_MODE::LIGHT ||
      mode == CrossPointSettings::SLEEP_SCREEN_MODE::BLANK) {
    SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM;
    SETTINGS.saveToFile();
    std::snprintf(note, sizeof(note), "%s", "Saved. Sleep screen is now Custom.");
  } else if (Storage.exists(kSleepRootBmp)) {
    std::snprintf(note, sizeof(note), "%s", "Saved, but /sleep.bmp is shown instead.");
  } else {
    std::snprintf(note, sizeof(note), "%s", "Saved to /sleep/.");
  }
}

// --- input ----------------------------------------------------------------------------

void WallFindActivity::loop() {
  using Button = MappedInputManager::Button;
  if (leaveSoon) {
    leaveSoon = false;
    shelf::leave(renderer, mappedInput);
    return;
  }
  // Read first, so the edge swipe (which is Back) is never skipped by a return.
  const bool back = mappedInput.wasReleased(Button::Back);
  if (state == State::Wifi || state == State::Working) return;

  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  int x = 0, y = 0;
  const bool tapped = mappedInput.wasScreenTapped(x, y);

  if (state == State::Sources) {
    int toggle = -1;
    if (tapped) {
      const int row = (y - 120) / kRowH;
      if (y >= 120 && row >= 0 && row < wallfind::kSourceCount) toggle = row;
    }
    if (back || (tapped && y >= height - kBarH)) {
      saveSettings();
      const bool none = !hasPicture;
      {
        RenderLock lock(*this);
        state = afterSources;
      }
      if (none) {
        showNext();  // nothing was showing: try with the sources as they are now
      } else {
        requestUpdate();
      }
      return;
    }
    if (mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::Right)) {
      sourceRow = (sourceRow + 1) % wallfind::kSourceCount;
      requestUpdate();
      return;
    }
    if (mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::Left)) {
      sourceRow = (sourceRow + wallfind::kSourceCount - 1) % wallfind::kSourceCount;
      requestUpdate();
      return;
    }
    if (mappedInput.wasReleased(Button::Confirm)) toggle = sourceRow;
    if (toggle >= 0) {
      sourceRow = toggle;
      settings.enabled[toggle] = !settings.enabled[toggle];
      if (settings.enabled[toggle]) dead[toggle] = false;  // turned back on: worth asking again
      requestUpdate();
    }
    return;
  }

  // Showing or Failed: the bar's four cells, and the keys.
  int cell = -1;
  if (tapped && y >= height - kBarH) cell = x * kCells / (width > 0 ? width : 1);
  if (back || cell == 0) {
    shelf::leave(renderer, mappedInput);
    return;
  }
  if (mappedInput.wasReleased(Button::Left) || cell == 1) {
    {
      RenderLock lock(*this);
      afterSources = state;
      state = State::Sources;
      sourceRow = 0;
    }
    requestUpdate();
    return;
  }
  const bool next = mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::Down) ||
                    mappedInput.wasReleased(Button::Right) || cell == 2 ||
                    (state == State::Failed && mappedInput.wasReleased(Button::Confirm));
  if (next) {
    showNext();
    return;
  }
  if (state == State::Showing && (mappedInput.wasReleased(Button::Confirm) || cell == 3)) {
    save();
    requestUpdate();
  }
}

// --- drawing --------------------------------------------------------------------------

void WallFindActivity::drawMessage(const char* title, const char* line) {
  const int mid = renderer.getScreenHeight() / 2;
  renderer.drawCenteredText(UI_12_FONT_ID, mid - 40, title, true, EpdFontFamily::BOLD);
  if (line != nullptr && line[0] != '\0') renderer.drawCenteredText(UI_10_FONT_ID, mid, line, true);
}

// The chevron the art download screen, BASIC and the Calculator draw.
void WallFindActivity::drawBackChevron(const int x, const int y, const int size, const bool black) {
  renderer.drawRoundedRect(x, y, size, size, 1, 8, black);
  const int midY = y + size / 2;
  const int armX = x + size / 2 + size / 8;
  renderer.drawLine(armX, midY - size / 5, armX - size / 5, midY, 3, black);
  renderer.drawLine(armX - size / 5, midY, armX, midY + size / 5, 3, black);
}

void WallFindActivity::drawTopBar(const char* title, const bool back) {
  const int width = renderer.getScreenWidth();
  renderer.fillRect(0, 0, width, kTopH, true);
  int safeTop = 0, safeRight = 0, safeBottom = 0, safeLeft = 0;
  renderer.getOrientedViewableTRBL(&safeTop, &safeRight, &safeBottom, &safeLeft);
  const int box = kTopH - safeTop - 8;
  const int textY = safeTop + (kTopH - safeTop - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  if (back) {
    const int boxX = 4;
    const int boxY = safeTop + 4;
    drawBackChevron(boxX, boxY, box, false);
    // A tap on it arrives as Button::Back, the same door as the edge swipe.
    HeaderBackTapTarget::set(boxX, boxY, box, box);
    renderer.drawText(UI_12_FONT_ID, boxX + box + 12, textY, title, false, EpdFontFamily::BOLD);
  } else {
    HeaderBackTapTarget::clear();
    renderer.drawText(UI_12_FONT_ID, 16, textY, title, false, EpdFontFamily::BOLD);
  }
}

void WallFindActivity::drawBar() {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int top = height - kBarH;
  renderer.fillRect(0, top, width, kBarH, false);
  renderer.drawLine(0, top, width, top, 2, true);

  char line[80];
  if (note[0] != '\0') {
    std::snprintf(line, sizeof(line), "%s", note);
  } else if (hasPicture) {
    std::snprintf(line, sizeof(line), "From %s", wallfind::sourceHost(shownSource));
  } else {
    line[0] = '\0';
  }
  if (line[0] != '\0') renderer.drawText(UI_10_FONT_ID, 12, top + 8, line, true);

  const char* labels[kCells] = {"BACK", "SOURCES", hasPicture ? "NEXT" : "TRY AGAIN",
                                hasPicture ? (saved ? "SAVED" : "SAVE") : ""};
  const int cellW = width / kCells;
  const int cellTop = top + 38;
  const int cellH = kBarH - 46;
  for (int i = 0; i < kCells; ++i) {
    if (labels[i][0] == '\0') continue;
    const int cx = i * cellW + 4;
    const bool filled = i == 3 && !saved;  // SAVE is the one to press
    if (filled) {
      renderer.fillRoundedRect(cx, cellTop, cellW - 8, cellH, 8, Color::Black);
    } else {
      renderer.drawRoundedRect(cx, cellTop, cellW - 8, cellH, 2, 8, true);
    }
    const int tw = renderer.getTextWidth(UI_10_FONT_ID, labels[i], EpdFontFamily::BOLD);
    if (i == 0) {
      // The back arrow, as on every header, inside the cell a tap on it leaves by.
      const int mark = cellH - 12;
      const int startX = cx + (cellW - 8 - (mark + 6 + tw)) / 2;
      drawBackChevron(startX, cellTop + 6, mark, true);
      renderer.drawText(UI_10_FONT_ID, startX + mark + 6, cellTop + (cellH - 22) / 2, labels[i], true,
                        EpdFontFamily::BOLD);
      continue;
    }
    renderer.drawText(UI_10_FONT_ID, cx + (cellW - 8 - tw) / 2, cellTop + (cellH - 22) / 2, labels[i], !filled,
                      EpdFontFamily::BOLD);
  }
}

void WallFindActivity::drawSources() {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  drawTopBar("SOURCES", true);
  renderer.drawCenteredText(UI_10_FONT_ID, 80, "Tap a site to turn it on or off.", true);
  for (int i = 0; i < wallfind::kSourceCount; ++i) {
    const auto s = static_cast<wallfind::Source>(i);
    const int y = 120 + i * kRowH;
    const bool on = i == sourceRow;
    if (on) {
      renderer.fillRect(8, y, width - 16, kRowH - 8, true);
    } else {
      renderer.drawRect(8, y, width - 16, kRowH - 8, 1, true);
    }
    renderer.drawText(UI_12_FONT_ID, 24, y + 10, wallfind::sourceTitle(s), !on, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, 24, y + 38, wallfind::sourceHost(s), !on);
    const char* mark = settings.enabled[i] ? "ON" : "OFF";
    const int mw = renderer.getTextWidth(UI_12_FONT_ID, mark, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, width - 32 - mw, y + 22, mark, !on, EpdFontFamily::BOLD);
  }
  const int top = height - kBarH;
  renderer.drawLine(0, top, width, top, 2, true);
  renderer.drawCenteredText(UI_10_FONT_ID, top + 16, "Pictures come from these sites when you", true);
  renderer.drawCenteredText(UI_10_FONT_ID, top + 40, "press NEXT. Tap here or Back when done.", true);
}

void WallFindActivity::drawPicture() {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  HalFile file;
  if (!Storage.openFileForRead(kTag, kViewBmp, file)) {
    drawMessage("NO PICTURE", "The picture could not be read.");
    drawBar();
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  const bool absolute = renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Absolute).supported();
  Bitmap bitmap(file, true, absolute && display.getController() == HalDisplay::Controller::SSD1677);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) {
    file.close();
    drawMessage("NO PICTURE", "The picture could not be read.");
    drawBar();
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  const int x = (width - bitmap.getWidth()) / 2;
  const int y = (height - bitmap.getHeight()) / 2;
  const auto drawAll = [&]() {
    if (!renderer.drawBitmap(bitmap, x > 0 ? x : 0, y > 0 ? y : 0, width, height, 0, 0)) return false;
    drawBar();
    return true;
  };

  // The BMP viewer's sequence: black and white first, then the two grey planes.
  renderer.clearScreen();
  if (!drawAll()) {
    file.close();
    renderer.clearScreen();
    drawMessage("NO PICTURE", "The picture could not be drawn.");
    drawBar();
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  if (!bitmap.hasGreyscale()) {
    file.close();
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  if (absolute && !renderer.displayGrayscaleBase(HalDisplay::GrayscaleMode::Absolute)) {
    file.close();
    return;
  }
  if (!absolute) renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
  bool planesReady = true;
  for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
    if (bitmap.rewindToData() != BmpReaderError::Ok) {
      planesReady = false;
      break;
    }
    renderer.clearScreen(absolute ? 0xFF : 0x00);
    renderer.setRenderMode(mode);
    if (!drawAll()) {
      planesReady = false;
      break;
    }
    if (mode == GfxRenderer::GRAYSCALE_LSB) {
      renderer.copyGrayscaleLsbBuffers();
    } else {
      renderer.copyGrayscaleMsbBuffers();
    }
  }
  if (planesReady) renderer.displayGrayBuffer();
  // The black-and-white frame again, for the next partial refresh.
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.clearScreen();
  if (bitmap.rewindToData() != BmpReaderError::Ok || !drawAll()) planesReady = false;
  renderer.cleanupGrayscaleWithFrameBuffer();
  file.close();
  if (!planesReady) renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}

void WallFindActivity::render(RenderLock&&) {
  renderer.clearScreen();
  switch (state) {
    case State::Wifi:
    case State::Working:
      // No arrow while a download holds the loop: nothing reads Back then.
      drawTopBar("WALLPAPER FINDER", false);
      drawMessage("ONE MOMENT", status);
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      break;
    case State::Sources:
      drawSources();
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      break;
    case State::Failed:
      drawTopBar("WALLPAPER FINDER", true);
      drawMessage("NO PICTURE", note);
      {
        // The bar's own line would repeat the note.
        char keep[sizeof(note)];
        std::snprintf(keep, sizeof(keep), "%s", note);
        note[0] = '\0';
        drawBar();
        std::snprintf(note, sizeof(note), "%s", keep);
      }
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      break;
    case State::Showing:
      // Full screen: the bar's BACK cell is the arrow here.
      HeaderBackTapTarget::clear();
      drawPicture();
      break;
  }
}
