#pragma once
// FORK CHANGE (CrossRetro): the Wallpaper Finder's rules, freestanding so
// host-tests/wallfind runs them on a PC: which sites it asks, how each site's
// list is read as it streams in, the handful of picks kept per site, the name
// a saved picture gets, and the on/off file for the sources.
//
// Nothing here touches the network or the card. WallFindActivity fetches a
// site's list, feeds the bytes to a Collector, and asks Picks for a link.
//
// The sites, as they answered on 2026-12-15:
//   E-InkWall       one JSON list of every picture (einkwall.ink/data/wallpapers.json);
//                   only the black-and-white category, PNG or JPEG.
//   EinkDeck        a JSON API that answers a random page of pictures; its image
//                   host resizes on request, so the device asks for 480x800 JPEG.
//   EinkDashboard   the wallpaper page's HTML; each "-240.webp" thumbnail has a
//                   full JPEG beside it under the same name.
//   ReaderBackdrops the home page's HTML links to picture pages; a picture page
//                   names its full image as "contentUrl". The site's /api/ is
//                   closed to programs by its robots.txt, so it is not used.

#include <cstddef>
#include <cstdint>

namespace wallfind {

enum class Source : uint8_t { EinkWall, EinkDeck, EinkDashboard, ReaderBackdrop };
constexpr int kSourceCount = 4;

// How each site is shown on the device and in the settings file.
const char* sourceTitle(Source s);  // "E-InkWall"
const char* sourceHost(Source s);   // "einkwall.ink", for the credit line
const char* sourceKey(Source s);    // "einkwall", for the file name and the settings file
// The page or list the site's picks come from.
const char* listUrl(Source s);

// Links kept per site: one list fetch gives this many tries before the site is
// asked again.
constexpr int kPicks = 5;
constexpr size_t kMaxUrl = 320;

// A small xorshift, seeded by the caller (esp_random on the device, a fixed
// seed in the tests), so the picks are repeatable in a test.
struct Rng {
  uint32_t state = 0x9E3779B9u;
  void seed(uint32_t s) { state = s != 0 ? s : 0x9E3779B9u; }
  uint32_t next();
  uint32_t below(uint32_t n);  // 0..n-1, 0 when n is 0
};

// Up to kPicks distinct links, chosen evenly from everything offered: a
// reservoir sample, so a list of 300 pictures streamed past keeps a fair five
// without holding the list.
struct Picks {
  char url[kPicks][kMaxUrl] = {};
  int count = 0;
  uint32_t seen = 0;      // distinct-looking offers so far, for the sampling odds
  uint32_t lastHash = 0;  // the previous offer: pages repeat a link back to back

  void clear();
  bool contains(const char* u) const;
  // Offers one link; a link already held is not offered twice.
  void offer(const char* u, Rng& rng);
  // Takes one at random out of the store. False when it is empty.
  bool take(char* out, size_t outSize, Rng& rng);
};

// Finds `prefix` in a byte stream and reports the run of accepted characters
// that follows it, across chunk boundaries.
class Scanner {
 public:
  using Accept = bool (*)(char c);
  using OnMatch = void (*)(void* ctx, const char* token, size_t len);
  Scanner(const char* prefix, Accept accept, OnMatch onMatch, void* ctx);
  void reset();
  void feed(const char* data, size_t len);

 private:
  void finish();
  const char* prefix_;
  size_t prefixLen_;
  Accept accept_;
  OnMatch onMatch_;
  void* ctx_;
  size_t matched_ = 0;
  bool capturing_ = false;
  bool overflow_ = false;
  char token_[kMaxUrl] = {};
  size_t tokenLen_ = 0;
};

// Reads one site's list as it streams in and offers each usable link to
// `picks`. One Collector per fetch.
class Collector {
 public:
  Collector(Source source, Picks& picks, Rng& rng);
  ~Collector();
  Collector(const Collector&) = delete;
  Collector& operator=(const Collector&) = delete;
  void feed(const char* data, size_t len);
  // Links offered (after the site's own rules), not only those kept.
  int offered() const { return offered_; }
  bool ok() const { return ok_; }  // false when memory for the parser ran out

  // Used by the parser and scanner callbacks.
  void offerRaw(const char* token, size_t len);
  void jsonKey(const char* key, size_t len);
  void jsonString(const char* value, size_t len);
  void jsonObjectEnd();

 private:
  Source source_;
  Picks& picks_;
  Rng& rng_;
  int offered_ = 0;
  bool ok_ = true;
  void* json_ = nullptr;  // StreamingJsonParser, for the JSON sources
  Scanner* scanner_ = nullptr;
  // The JSON object being read: E-InkWall's url and category.
  char key_[24] = {};
  char url_[kMaxUrl] = {};
  bool blackAndWhite_ = false;
};

// ReaderBackdrops: the full image a picture page names. Feed the page; the
// first "contentUrl" that is an https link wins.
class ImageLinkFinder {
 public:
  ImageLinkFinder();
  void feed(const char* data, size_t len);
  bool found() const { return found_; }
  const char* url() const { return url_; }
  void take(const char* token, size_t len);

 private:
  Scanner scanner_;
  bool found_ = false;
  char url_[kMaxUrl] = {};
};

enum class ImageKind : uint8_t { Unknown, Png, Jpeg };
// From the first bytes of a download, not its name: a site may serve JPEG
// under .png.
ImageKind sniff(const uint8_t* head, size_t len);

// "/sleep/einkwall-rb-hf40kk27e0c3gpf.bmp" from the source and the link the
// picture came from (the picture page for ReaderBackdrops). Lower case, letters,
// digits and dashes only, so every card's file system takes it.
bool saveName(Source s, const char* url, char* out, size_t outSize);

// Which sources are on. All on by default; nothing is fetched until the app is
// opened and asked.
struct Settings {
  bool enabled[kSourceCount] = {true, true, true, true};
  int enabledCount() const;
};
// "einkwall=1\neinkdeck=0\n..." Unknown lines and sources are ignored, so a
// file written by a newer build still reads.
void parseSettings(const char* text, size_t len, Settings& out);
size_t formatSettings(const Settings& s, char* out, size_t outSize);

}  // namespace wallfind
