#include "ArtDownloadActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <ZipFile.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

#include "../../activities/network/WifiSelectionActivity.h"
#include "../../components/HeaderBackTapTarget.h"
#include "DevMode.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"

namespace {
constexpr const char* kListTmp = "/.crosspoint/art-list.tmp";
constexpr int kBarHeight = 56;
constexpr size_t kMaxZipEntries = 512;

// Writes an unpacked entry to the card and keeps its CRC-32 as it goes, so the
// result can be checked against the CRC the zip itself records.
class CrcSink final : public Print {
 public:
  explicit CrcSink(HalFile& file) : file_(file) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    const size_t written = file_.write(p, n);
    crc_ = artpack::crc32(crc_, p, written);
    total_ += written;
    if (total_ - yielded_ >= 32768) {
      delay(1);
      yielded_ = total_;
    }
    return written;
  }
  uint32_t crc() const { return crc_; }

 private:
  HalFile& file_;
  uint32_t crc_ = 0;
  size_t total_ = 0, yielded_ = 0;
};

struct ZipEntry {
  char name[artpack::kMaxName]{};
  uint32_t crc = 0;
};
}  // namespace

ArtDownloadActivity::ArtDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const char* pack,
                                         const char* title)
    : Activity("ArtDownload", renderer, mappedInput), pack(pack), title(title) {}

void ArtDownloadActivity::onEnter() {
  Activity::onEnter();
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifi(!result.isCancelled); });
}

void ArtDownloadActivity::onExit() {
  Activity::onExit();
  // As the font downloader does: Wi-Fi leaves the heap fragmented, so the way
  // out is a restart to the home screen. Not when Developer Mode holds the radio.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void ArtDownloadActivity::failWith(const char* text) {
  RenderLock lock(*this);
  std::snprintf(message, sizeof(message), "%s", text);
  state = State::Failed;
}

void ArtDownloadActivity::onWifi(const bool connected) {
  if (!connected) {
    finish();
    return;
  }
  {
    RenderLock lock(*this);
    state = State::Loading;
  }
  requestUpdateAndWait();
  if (loadList()) {
    RenderLock lock(*this);
    state = State::Ready;
  }
  requestUpdate();
}

bool ArtDownloadActivity::loadList() {
  manifest = makeUniqueNoThrow<artpack::Manifest>();
  if (!manifest) {
    failWith("Not enough memory for the art list.");
    return false;
  }
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    failWith("Not enough memory to connect. Restart and try again.");
    return false;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  const std::string url = std::string(CROSSRETRO_ART_URL) + "art.txt";
  if (HttpDownloader::downloadToFile(url, kListTmp) != HttpDownloader::OK) {
    LOG_ERR("ART", "Could not fetch %s", url.c_str());
    failWith("Could not reach the art download.");
    return false;
  }
  HalFile file;
  if (!Storage.openFileForRead("ART", kListTmp, file)) {
    failWith("Could not read the art list.");
    return false;
  }
  const uint64_t size = file.fileSize64();
  auto text = makeUniqueNoThrow<char[]>(artpack::kMaxListBytes);
  if (!text || size > artpack::kMaxListBytes) {
    file.close();
    Storage.remove(kListTmp);
    failWith("The art list is too large.");
    return false;
  }
  const int got = file.read(text.get(), size_t(size));
  file.close();
  Storage.remove(kListTmp);
  char error[64]{};
  if (got != int(size) || !artpack::parse(text.get(), size_t(size), *manifest, error, sizeof(error))) {
    LOG_ERR("ART", "Bad art list: %s", error);
    failWith("The art list could not be read.");
    return false;
  }
  fileTotal = artpack::fileCount(*manifest, pack);
  packBytes = artpack::totalBytes(*manifest, pack);
  if (fileTotal == 0) {
    failWith("This release has no art for this app.");
    return false;
  }
  return true;
}

bool ArtDownloadActivity::fileMatches(const char* path, const artpack::File& file) {
  HalFile f;
  if (!Storage.openFileForRead("ART", path, f)) return false;
  if (f.fileSize64() != file.bytes) {
    f.close();
    return false;
  }
  uint8_t buffer[512];
  uint32_t crc = 0;
  while (true) {
    const int n = f.read(buffer, sizeof(buffer));
    if (n <= 0) break;
    crc = artpack::crc32(crc, buffer, size_t(n));
  }
  f.close();
  return crc == file.crc32;
}

void ArtDownloadActivity::downloadAll() {
  const char* folder = artpack::folderFor(pack);
  if (!folder || !Storage.ensureDirectoryExists(folder)) {
    failWith("Could not make the folder on the card.");
    return;
  }
  for (int i = 0; i < manifest->count; ++i) {
    const artpack::File& file = manifest->files[i];
    if (std::strcmp(file.pack, pack) != 0) continue;
    {
      RenderLock lock(*this);
      ++fileIndex;
      fileDone = 0;
      fileSize = file.bytes;
    }
    requestUpdate(true);
    lastPaintMs = millis();

    char path[96];
    char asset[artpack::kMaxPack + artpack::kMaxName + 2];
    const bool archive = artpack::isArchive(file);
    // A zip waits outside the pack's folder until it is unpacked.
    if (archive) {
      std::snprintf(path, sizeof(path), "/.crosspoint/art-%s.zip", pack);
    } else {
      std::snprintf(path, sizeof(path), "%s%s", folder, file.name);
    }
    if (!artpack::assetName(file, asset, sizeof(asset))) {
      failWith("A file name in the art list is too long.");
      return;
    }
    if (fileMatches(path, file)) {  // already here from an earlier try
      if (archive && !unpack(path, folder)) return;
      continue;
    }

    const std::string url = std::string(CROSSRETRO_ART_URL) + asset;
    const auto result = HttpDownloader::downloadToFile(
        url, path,
        [this](size_t done, size_t total) {
          fileDone = done;
          if (total) fileSize = total;
          mappedInput.update(true);
          if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) cancel = true;
          // Each repaint drives the panel again; once every 5 s is plenty.
          if (millis() - lastPaintMs >= 5000) {
            lastPaintMs = millis();
            requestUpdate(true);
          }
        },
        // GitHub answers a release asset with a redirect; the CRC check below
        // stands in for a second TLS session's memory.
        &cancel, "", "", {}, /*downgradeRedirectsToHttp=*/true);

    if (result == HttpDownloader::ABORTED) {
      // What finished stays; the next try keeps every file that checks out.
      failWith("Cancelled.");
      finish();
      return;
    }
    if (result != HttpDownloader::OK) {
      LOG_ERR("ART", "Download failed: %s (%d)", asset, int(result));
      failWith("A download failed. Try again.");
      return;
    }
    if (!fileMatches(path, file)) {
      LOG_ERR("ART", "Check failed: %s", path);
      Storage.remove(path);
      failWith("A file did not match the art list. Try again.");
      return;
    }
    if (archive && !unpack(path, folder)) return;
  }
  RenderLock lock(*this);
  state = State::Done;
}

bool ArtDownloadActivity::unpack(const char* zipPath, const char* folder) {
  const std::string archive(zipPath);  // ZipFile keeps a reference to it
  ZipFile zip{archive};
  std::vector<ZipEntry> entries;
  bool bad = false;
  const bool listed = zip.enumerateFileEntries([&](std::string_view name, uint32_t crc, uint32_t) {
    if (bad || (!name.empty() && name.back() == '/')) return;  // a folder entry: nothing to write
    ZipEntry entry;
    if (name.size() >= sizeof(entry.name) || entries.size() >= kMaxZipEntries) {
      bad = true;
      return;
    }
    std::memcpy(entry.name, name.data(), name.size());
    entry.crc = crc;
    // Plain names only: an entry with a folder in it, or a name that climbs
    // out with "..", is refused, so a zip can only fill the pack's folder.
    if (!artpack::safeName(entry.name)) {
      bad = true;
      return;
    }
    entries.push_back(entry);
  });
  if (!listed || bad || entries.empty()) {
    LOG_ERR("ART", "Bad zip: %s", zipPath);
    Storage.remove(zipPath);
    failWith("The art zip could not be read. Try again.");
    return false;
  }
  {
    RenderLock lock(*this);
    unpacking = true;
    unpackIndex = 0;
    unpackTotal = int(entries.size());
  }
  requestUpdate(true);
  lastPaintMs = millis();
  char path[96];
  for (const ZipEntry& entry : entries) {
    unpackIndex++;
    mappedInput.update(true);
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
      // The zip stays, so the next try unpacks without downloading again.
      failWith("Cancelled.");
      finish();
      return false;
    }
    if (millis() - lastPaintMs >= 5000) {
      lastPaintMs = millis();
      requestUpdate(true);
    }
    std::snprintf(path, sizeof(path), "%s%s", folder, entry.name);
    HalFile out;
    if (!Storage.openFileForWrite("ART", path, out)) {
      failWith("Could not write to the card.");
      return false;
    }
    CrcSink sink(out);
    const bool ok = zip.readFileToStream(entry.name, sink, 4096);
    out.flush();
    out.close();
    if (!ok || sink.crc() != entry.crc) {
      LOG_ERR("ART", "Unpack failed: %s", entry.name);
      Storage.remove(path);
      failWith("A file in the zip did not unpack. Try again.");
      return false;
    }
  }
  Storage.remove(zipPath);  // unpacked and checked: give the card its space back
  RenderLock lock(*this);
  unpacking = false;
  return true;
}

void ArtDownloadActivity::loop() {
  if (state == State::Downloading) {
    downloadAll();
    requestUpdate();
    return;
  }
  if (state == State::Wifi || state == State::Loading) return;
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  int x = 0, y = 0;
  const bool go = mappedInput.wasPressed(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y);
  if (!go) return;
  if (state == State::Ready) {
    {
      RenderLock lock(*this);
      state = State::Downloading;
      cancel = false;
      fileIndex = 0;
      unpacking = false;
    }
    requestUpdateAndWait();
  } else {
    finish();  // Done or Failed: a tap leaves, and leaving restarts
  }
}

void ArtDownloadActivity::render(RenderLock&&) {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  renderer.clearScreen();
  renderer.fillRect(0, 0, width, kBarHeight, true);
  // The back chevron BASIC and the Calculator draw, recorded in
  // HeaderBackTapTarget so a tap on it arrives as Button::Back. Not while
  // Wi-Fi is being chosen or the list is loading: nothing reads Back then.
  if (state != State::Wifi && state != State::Loading) {
    int safeTop = 0, safeRight = 0, safeBottom = 0, safeLeft = 0;
    renderer.getOrientedViewableTRBL(&safeTop, &safeRight, &safeBottom, &safeLeft);
    const int box = kBarHeight - safeTop - 8;
    const int boxX = 4;
    const int boxY = safeTop + 4;
    renderer.drawRoundedRect(boxX, boxY, box, box, 1, 8, false);
    const int midY = boxY + box / 2;
    const int armX = boxX + box / 2 + box / 8;
    renderer.drawLine(armX, midY - box / 5, armX - box / 5, midY, 3, false);
    renderer.drawLine(armX - box / 5, midY, armX, midY + box / 5, 3, false);
    HeaderBackTapTarget::set(boxX, boxY, box, box);
    renderer.drawText(UI_12_FONT_ID, boxX + box + 12, 18, title, false, EpdFontFamily::BOLD);
  } else {
    HeaderBackTapTarget::clear();
    renderer.drawText(UI_12_FONT_ID, 16, 18, title, false, EpdFontFamily::BOLD);
  }
  const int mid = height / 2;
  char line[96];
  char size[24];
  switch (state) {
    case State::Wifi:
    case State::Loading:
      renderer.drawCenteredText(UI_12_FONT_ID, mid - 20, "FINDING THE ART...", true, EpdFontFamily::BOLD);
      break;
    case State::Ready:
      artpack::formatBytes(packBytes, size, sizeof(size));
      renderer.drawCenteredText(UI_12_FONT_ID, mid - 80, "DOWNLOAD THE ART", true, EpdFontFamily::BOLD);
      if (fileTotal == 1) {
        std::snprintf(line, sizeof(line), "%s, from CrossRetro on GitHub", size);
      } else {
        std::snprintf(line, sizeof(line), "%d files, %s, from CrossRetro on GitHub", fileTotal, size);
      }
      renderer.drawCenteredText(UI_10_FONT_ID, mid - 36, line, true);
      renderer.drawCenteredText(UI_10_FONT_ID, mid - 10, "Artwork by CrossNext (MIT).", true);
      renderer.drawCenteredText(UI_12_FONT_ID, mid + 50, "TAP TO START", true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, mid + 84, "Back cancels", true);
      break;
    case State::Downloading: {
      if (unpacking) {
        std::snprintf(line, sizeof(line), "UNPACKING %d OF %d", unpackIndex, unpackTotal);
      } else if (fileTotal == 1) {
        std::snprintf(line, sizeof(line), "DOWNLOADING");
      } else {
        std::snprintf(line, sizeof(line), "FILE %d OF %d", fileIndex, fileTotal);
      }
      renderer.drawCenteredText(UI_12_FONT_ID, mid - 60, line, true, EpdFontFamily::BOLD);
      const int barX = 40, barW = width - 80, barY = mid - 12, barH = 24;
      renderer.drawRect(barX, barY, barW, barH, true);
      size_t done = fileDone, total = fileSize;
      if (unpacking) {
        done = size_t(unpackIndex);
        total = size_t(unpackTotal);
      }
      if (total > 0) {
        const int filled = int(uint64_t(barW - 4) * std::min(done, total) / total);
        renderer.fillRect(barX + 2, barY + 2, filled, barH - 4, true);
      }
      artpack::formatBytes(packBytes, size, sizeof(size));
      std::snprintf(line, sizeof(line), "%s in all. Back cancels.", size);
      renderer.drawCenteredText(UI_10_FONT_ID, mid + 40, line, true);
      break;
    }
    case State::Done:
      renderer.drawCenteredText(UI_12_FONT_ID, mid - 40, "ART INSTALLED", true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, mid, "Tap to restart, then open the app again.", true);
      break;
    case State::Failed:
      renderer.drawCenteredText(UI_12_FONT_ID, mid - 40, "THE DOWNLOAD STOPPED", true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, mid, message, true);
      renderer.drawCenteredText(UI_10_FONT_ID, mid + 34, "Tap or Back to leave.", true);
      break;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
