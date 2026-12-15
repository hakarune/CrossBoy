#include "WallFindCore.h"

#include <StreamingJsonParser.h>

#include <cstdio>
#include <cstring>
#include <new>

namespace wallfind {

namespace {

struct SourceInfo {
  const char* title;
  const char* host;
  const char* key;
  const char* list;
};

// The EinkDeck list asks for a random page of public pictures, as the site's
// own home page does.
constexpr SourceInfo kSources[kSourceCount] = {
    {"E-InkWall", "einkwall.ink", "einkwall", "https://einkwall.ink/data/wallpapers.json"},
    {"EinkDeck", "einkdeck.com", "einkdeck",
     "https://api.einkdeck.com/services/"
     "images?app_id=einkdeck&page_size=10&is_public=true&search_mode=any&random=true"},
    {"EinkDashboard", "einkdashboard.com", "einkdashboard", "https://einkdashboard.com/e-ink-wallpaper"},
    {"ReaderBackdrops", "readerbackdrop.com", "readerbackdrop", "https://www.readerbackdrop.com/"},
};

// What EinkDeck's image host is asked for: the screen's size, cropped to fill,
// as a JPEG the device decodes.
constexpr char kDeckResize[] = "?width=480&height=800&fit=cover&format=jpeg&quality=85";
constexpr char kDashboardBase[] = "https://einkdashboard.com/wallpapers/";
constexpr char kBackdropBase[] = "https://www.readerbackdrop.com/backgrounds/";

const SourceInfo& info(const Source s) { return kSources[static_cast<int>(s) % kSourceCount]; }

bool startsWith(const char* s, size_t len, const char* prefix) {
  const size_t n = std::strlen(prefix);
  return len >= n && std::memcmp(s, prefix, n) == 0;
}

bool endsWith(const char* s, size_t len, const char* suffix) {
  const size_t n = std::strlen(suffix);
  return len >= n && std::memcmp(s + len - n, suffix, n) == 0;
}

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool endsWithNoCase(const char* s, size_t len, const char* suffix) {
  const size_t n = std::strlen(suffix);
  if (len < n) return false;
  for (size_t i = 0; i < n; ++i) {
    if (lower(s[len - n + i]) != suffix[i]) return false;
  }
  return true;
}

// The image formats the device decodes. WebP, which a few E-InkWall pictures
// are, is not one of them.
bool decodableName(const char* s, size_t len) {
  return endsWithNoCase(s, len, ".png") || endsWithNoCase(s, len, ".jpg") || endsWithNoCase(s, len, ".jpeg");
}

bool slugChar(const char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }
bool pathChar(const char c) { return slugChar(c) || c == '/' || c == '.' || c == '_'; }
bool idChar(const char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
bool quotedChar(const char c) { return c != '"' && c != '\\' && c != '<' && c != '>' && c > ' '; }

void onScan(void* ctx, const char* token, const size_t len) { static_cast<Collector*>(ctx)->offerRaw(token, len); }
void onJsonKey(void* ctx, const char* key, const size_t len) { static_cast<Collector*>(ctx)->jsonKey(key, len); }
void onJsonString(void* ctx, const char* value, const size_t len) {
  static_cast<Collector*>(ctx)->jsonString(value, len);
}
void onJsonObjectEnd(void* ctx) { static_cast<Collector*>(ctx)->jsonObjectEnd(); }
void onJsonIgnoreText(void*, const char*, size_t) {}
void onJsonIgnoreBool(void*, bool) {}
void onJsonIgnore(void*) {}

void onImageLink(void* ctx, const char* token, const size_t len) {
  static_cast<ImageLinkFinder*>(ctx)->take(token, len);
}

void copyText(char* out, const size_t outSize, const char* s, const size_t len) {
  if (outSize == 0) return;
  const size_t n = len < outSize - 1 ? len : outSize - 1;
  std::memcpy(out, s, n);
  out[n] = '\0';
}

}  // namespace

const char* sourceTitle(const Source s) { return info(s).title; }
const char* sourceHost(const Source s) { return info(s).host; }
const char* sourceKey(const Source s) { return info(s).key; }
const char* listUrl(const Source s) { return info(s).list; }

// --- Rng ---------------------------------------------------------------------

uint32_t Rng::next() {
  uint32_t x = state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state = x;
  return x;
}

uint32_t Rng::below(const uint32_t n) { return n == 0 ? 0 : next() % n; }

// --- Picks -------------------------------------------------------------------

void Picks::clear() {
  count = 0;
  seen = 0;
  lastHash = 0;
}

bool Picks::contains(const char* u) const {
  for (int i = 0; i < count; ++i) {
    if (std::strcmp(url[i], u) == 0) return true;
  }
  return false;
}

void Picks::offer(const char* u, Rng& rng) {
  if (u == nullptr || u[0] == '\0' || std::strlen(u) >= kMaxUrl) return;
  // FNV-1a of the link: the same link twice in a row (a thumbnail's src and its
  // srcset) is one offer, not two chances.
  uint32_t hash = 2166136261u;
  for (const char* p = u; *p != '\0'; ++p) hash = (hash ^ static_cast<uint8_t>(*p)) * 16777619u;
  if (hash == lastHash) return;
  lastHash = hash;
  if (contains(u)) return;
  ++seen;
  if (count < kPicks) {
    std::snprintf(url[count++], kMaxUrl, "%s", u);
    return;
  }
  // Algorithm R: the n-th offer replaces a held one with probability k/n.
  const uint32_t slot = rng.below(seen);
  if (slot < static_cast<uint32_t>(kPicks)) std::snprintf(url[slot], kMaxUrl, "%s", u);
}

bool Picks::take(char* out, const size_t outSize, Rng& rng) {
  if (count == 0) return false;
  const int i = static_cast<int>(rng.below(static_cast<uint32_t>(count)));
  std::snprintf(out, outSize, "%s", url[i]);
  --count;
  if (i != count) std::memcpy(url[i], url[count], kMaxUrl);
  url[count][0] = '\0';
  return true;
}

// --- Scanner -----------------------------------------------------------------

Scanner::Scanner(const char* prefix, const Accept accept, const OnMatch onMatch, void* ctx)
    : prefix_(prefix), prefixLen_(std::strlen(prefix)), accept_(accept), onMatch_(onMatch), ctx_(ctx) {}

void Scanner::reset() {
  matched_ = 0;
  capturing_ = false;
  overflow_ = false;
  tokenLen_ = 0;
}

void Scanner::finish() {
  if (!overflow_ && tokenLen_ > 0) {
    token_[tokenLen_] = '\0';
    onMatch_(ctx_, token_, tokenLen_);
  }
  capturing_ = false;
  overflow_ = false;
  tokenLen_ = 0;
  matched_ = 0;
}

void Scanner::feed(const char* data, const size_t len) {
  for (size_t i = 0; i < len; ++i) {
    const char c = data[i];
    if (capturing_) {
      if (accept_(c)) {
        if (tokenLen_ + 1 < sizeof(token_)) {
          token_[tokenLen_++] = c;
        } else {
          overflow_ = true;  // far longer than any link: dropped, not cut short
        }
        continue;
      }
      finish();
      // fall through: this character may start the next prefix
    }
    if (c == prefix_[matched_]) {
      if (++matched_ == prefixLen_) {
        capturing_ = true;
        matched_ = 0;
      }
    } else {
      matched_ = (c == prefix_[0]) ? 1 : 0;
    }
  }
}

// --- Collector -----------------------------------------------------------------

Collector::Collector(const Source source, Picks& picks, Rng& rng) : source_(source), picks_(picks), rng_(rng) {
  switch (source_) {
    case Source::EinkWall:
    case Source::EinkDeck: {
      JsonCallbacks cb{};
      cb.ctx = this;
      cb.onKey = onJsonKey;
      cb.onString = onJsonString;
      cb.onNumber = onJsonIgnoreText;
      cb.onBool = onJsonIgnoreBool;
      cb.onNull = onJsonIgnore;
      cb.onObjectStart = onJsonIgnore;
      cb.onObjectEnd = onJsonObjectEnd;
      cb.onArrayStart = onJsonIgnore;
      cb.onArrayEnd = onJsonIgnore;
      auto* parser = new (std::nothrow) StreamingJsonParser(cb);
      if (parser == nullptr) {
        ok_ = false;
      } else {
        json_ = parser;
      }
      break;
    }
    case Source::EinkDashboard:
      scanner_ = new (std::nothrow) Scanner("/wallpapers/", pathChar, onScan, this);
      ok_ = scanner_ != nullptr;
      break;
    case Source::ReaderBackdrop:
      scanner_ = new (std::nothrow) Scanner("/backgrounds/", idChar, onScan, this);
      ok_ = scanner_ != nullptr;
      break;
  }
}

Collector::~Collector() {
  delete static_cast<StreamingJsonParser*>(json_);
  delete scanner_;
}

void Collector::feed(const char* data, const size_t len) {
  if (json_ != nullptr) static_cast<StreamingJsonParser*>(json_)->feed(data, len);
  if (scanner_ != nullptr) scanner_->feed(data, len);
}

void Collector::offerRaw(const char* token, const size_t len) {
  char link[kMaxUrl];
  switch (source_) {
    case Source::EinkWall:
      if (!startsWith(token, len, "https://") || !decodableName(token, len)) return;
      copyText(link, sizeof(link), token, len);
      break;
    case Source::EinkDeck: {
      // Any picture: the image host turns it into a JPEG of the screen's size.
      if (!startsWith(token, len, "https://images.einkdeck.com/")) return;
      if (std::memchr(token, '?', len) != nullptr) return;
      if (len + sizeof(kDeckResize) >= sizeof(link)) return;
      std::memcpy(link, token, len);
      std::memcpy(link + len, kDeckResize, sizeof(kDeckResize));
      break;
    }
    case Source::EinkDashboard: {
      // "gallery/020-reeds-240.webp" -> ".../gallery/020-reeds.jpg"
      constexpr char kThumb[] = "-240.webp";
      if (!(startsWith(token, len, "gallery/") || startsWith(token, len, "evergreen/"))) return;
      if (!endsWith(token, len, kThumb)) return;
      const size_t stem = len - (sizeof(kThumb) - 1);
      const int n = std::snprintf(link, sizeof(link), "%s%.*s.jpg", kDashboardBase, static_cast<int>(stem), token);
      if (n <= 0 || static_cast<size_t>(n) >= sizeof(link)) return;
      break;
    }
    case Source::ReaderBackdrop: {
      // The picture pages' ids are 15 letters and digits today; a range, so a
      // slightly different length still counts and "/backgrounds/new" does not.
      if (len < 10 || len > 24) return;
      const int n = std::snprintf(link, sizeof(link), "%s%.*s", kBackdropBase, static_cast<int>(len), token);
      if (n <= 0 || static_cast<size_t>(n) >= sizeof(link)) return;
      break;
    }
  }
  ++offered_;
  picks_.offer(link, rng_);
}

void Collector::jsonKey(const char* key, const size_t len) { copyText(key_, sizeof(key_), key, len); }

void Collector::jsonString(const char* value, const size_t len) {
  if (source_ == Source::EinkDeck) {
    if (std::strcmp(key_, "image_url") == 0) offerRaw(value, len);
    return;
  }
  // E-InkWall: an object's "url" and "category" arrive in either order; the
  // decision waits for the object to close.
  if (std::strcmp(key_, "url") == 0) {
    copyText(url_, sizeof(url_), value, len);
  } else if (std::strcmp(key_, "category") == 0) {
    blackAndWhite_ = len == 15 && std::memcmp(value, "black-and-white", 15) == 0;
  }
}

void Collector::jsonObjectEnd() {
  if (source_ == Source::EinkWall && url_[0] != '\0' && blackAndWhite_) offerRaw(url_, std::strlen(url_));
  url_[0] = '\0';
  blackAndWhite_ = false;
  key_[0] = '\0';
}

// --- ImageLinkFinder -------------------------------------------------------------

ImageLinkFinder::ImageLinkFinder() : scanner_("\"contentUrl\":\"", quotedChar, onImageLink, this) {}

void ImageLinkFinder::feed(const char* data, const size_t len) {
  if (!found_) scanner_.feed(data, len);
}

void ImageLinkFinder::take(const char* token, const size_t len) {
  if (found_ || !startsWith(token, len, "https://") || len >= sizeof(url_)) return;
  copyText(url_, sizeof(url_), token, len);
  found_ = true;
}

// --- the rest ------------------------------------------------------------------

ImageKind sniff(const uint8_t* head, const size_t len) {
  if (len >= 8 && head[0] == 0x89 && head[1] == 'P' && head[2] == 'N' && head[3] == 'G') return ImageKind::Png;
  if (len >= 3 && head[0] == 0xFF && head[1] == 0xD8 && head[2] == 0xFF) return ImageKind::Jpeg;
  return ImageKind::Unknown;
}

bool saveName(const Source s, const char* url, char* out, const size_t outSize) {
  if (url == nullptr || out == nullptr || outSize == 0) return false;
  // The last path segment, before any query, without its extension.
  const char* end = url + std::strlen(url);
  if (const char* q = std::strchr(url, '?')) end = q;
  const char* start = end;
  while (start > url && start[-1] != '/') --start;
  const char* dot = end;
  for (const char* p = start; p < end; ++p) {
    if (*p == '.') dot = p;
  }
  char slug[48];
  size_t n = 0;
  bool dash = false;
  for (const char* p = start; p < dot && n < sizeof(slug) - 1; ++p) {
    const char c = lower(*p);
    if (slugChar(c) && c != '-') {
      slug[n++] = c;
      dash = false;
    } else if (n > 0 && !dash) {
      slug[n++] = '-';
      dash = true;
    }
  }
  while (n > 0 && slug[n - 1] == '-') --n;
  slug[n] = '\0';
  if (n == 0) return false;
  const int used = std::snprintf(out, outSize, "/sleep/%s-%s.bmp", sourceKey(s), slug);
  return used > 0 && static_cast<size_t>(used) < outSize;
}

int Settings::enabledCount() const {
  int n = 0;
  for (const bool on : enabled) n += on ? 1 : 0;
  return n;
}

void parseSettings(const char* text, const size_t len, Settings& out) {
  out = Settings{};
  size_t i = 0;
  while (i < len) {
    size_t lineEnd = i;
    while (lineEnd < len && text[lineEnd] != '\n') ++lineEnd;
    const char* line = text + i;
    size_t lineLen = lineEnd - i;
    if (lineLen > 0 && line[lineLen - 1] == '\r') --lineLen;
    const char* eq = static_cast<const char*>(std::memchr(line, '=', lineLen));
    if (eq != nullptr) {
      const size_t keyLen = static_cast<size_t>(eq - line);
      const char value = (eq + 1 < line + lineLen) ? eq[1] : '\0';
      for (int s = 0; s < kSourceCount; ++s) {
        const char* key = kSources[s].key;
        if (std::strlen(key) == keyLen && std::memcmp(key, line, keyLen) == 0) {
          if (value == '0') out.enabled[s] = false;
          if (value == '1') out.enabled[s] = true;
        }
      }
    }
    i = lineEnd + 1;
  }
}

size_t formatSettings(const Settings& s, char* out, const size_t outSize) {
  size_t used = 0;
  for (int i = 0; i < kSourceCount; ++i) {
    const int n = std::snprintf(out + used, outSize > used ? outSize - used : 0, "%s=%d\n", kSources[i].key,
                                s.enabled[i] ? 1 : 0);
    if (n <= 0 || used + static_cast<size_t>(n) >= outSize) return 0;
    used += static_cast<size_t>(n);
  }
  return used;
}

}  // namespace wallfind
