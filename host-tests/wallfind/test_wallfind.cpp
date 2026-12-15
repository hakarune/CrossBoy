// Host tests for the Wallpaper Finder's rules (src/apps_local/wallfind/WallFindCore).
// The fixtures copy the shape of each site's answer as it was on 2026-12-15,
// cut down to a few entries. Every list is fed whole and again a byte at a time,
// because the device gets them in whatever chunks the network delivers.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "WallFindCore.h"

using namespace wallfind;

static int checks = 0;
static int failed = 0;

static void check(const bool ok, const char* what, const std::string& detail = "") {
  ++checks;
  if (!ok) {
    ++failed;
    std::printf("FAIL %s", what);
    if (!detail.empty()) std::printf("  got: %s", detail.c_str());
    std::printf("\n");
  }
}

// Every link a list yields, with a store big enough to keep them all: offers
// pass through Picks, so collect them by draining a fresh store per offer.
static std::vector<std::string> collect(const Source source, const std::string& body, const size_t chunk) {
  Rng rng;
  rng.seed(7);
  Picks picks;
  Collector c(source, picks, rng);
  for (size_t i = 0; i < body.size(); i += chunk) {
    c.feed(body.data() + i, std::min(chunk, body.size() - i));
  }
  std::vector<std::string> out;
  char link[kMaxUrl];
  while (picks.take(link, sizeof(link), rng)) out.push_back(link);
  std::sort(out.begin(), out.end());
  return out;
}

static std::string join(const std::vector<std::string>& v) {
  std::string s;
  for (const auto& x : v) s += x + " ";
  return s;
}

static void bothWays(const Source source, const std::string& body, const std::vector<std::string>& want,
                     const char* what) {
  std::vector<std::string> sorted = want;
  std::sort(sorted.begin(), sorted.end());
  const auto whole = collect(source, body, body.size());
  const auto bytes = collect(source, body, 1);
  check(whole == sorted, what, join(whole));
  check(bytes == sorted, (std::string(what) + ", a byte at a time").c_str(), join(bytes));
}

static void testEinkWall() {
  const std::string body =
      R"({"data":[)"
      R"({"id":1,"url":"https://img.einkwall.ink/wallpapers/quote/rb-a.png","file":"rb-a.png","category":"quote","width":768,"height":1024},)"
      R"({"id":783,"url":"https://img.einkwall.ink/wallpapers/black-and-white/rb-hf40kk27e0c3gpf.png","category":"black-and-white","width":1264,"height":1680},)"
      R"({"id":784,"category":"black-and-white","url":"https://img.einkwall.ink/wallpapers/black-and-white/rb-b.JPG","width":1072},)"
      R"({"id":785,"url":"https://img.einkwall.ink/wallpapers/black-and-white/rb-c.webp","category":"black-and-white"},)"
      R"({"id":786,"url":"http://img.einkwall.ink/wallpapers/black-and-white/rb-d.png","category":"black-and-white"})"
      R"(],"total":1090,"pageSize":12})";
  bothWays(Source::EinkWall, body,
           {"https://img.einkwall.ink/wallpapers/black-and-white/rb-hf40kk27e0c3gpf.png",
            "https://img.einkwall.ink/wallpapers/black-and-white/rb-b.JPG"},
           "E-InkWall keeps black-and-white PNG and JPEG over https, in either key order");
}

static void testEinkDeck() {
  const std::string body =
      R"({"status":"success","images":[)"
      R"({"id":"36a3","image_url":"https://images.einkdeck.com/images/ad53/20250925/transformed_20_1758727362.png","image_name":"transformed_20_1758727362.png","tags":["Objects","Text"],"metadata":{}},)"
      R"({"id":"7069","image_url":"https://images.einkdeck.com/images/ad53/generated_20251123_014818_2563.png","metadata":{"size":"1024x1536"},"reference_images":["image.png"]},)"
      R"({"id":"x","image_url":"https://elsewhere.example/a.png"})"
      R"(],"has_more":true})";
  const std::string resize = "?width=480&height=800&fit=cover&format=jpeg&quality=85";
  bothWays(Source::EinkDeck, body,
           {"https://images.einkdeck.com/images/ad53/20250925/transformed_20_1758727362.png" + resize,
            "https://images.einkdeck.com/images/ad53/generated_20251123_014818_2563.png" + resize},
           "EinkDeck asks its image host for a 480x800 JPEG, and only its own host");
}

static void testEinkDashboard() {
  const std::string body =
      R"(<li data-evergreen-wallpaper-id="misty-pines"><a href="/wallpapers/evergreen/misty-pines.jpg">)"
      R"(<img srcset="/wallpapers/evergreen/misty-pines-240.webp 240w, /wallpapers/evergreen/misty-pines-480.webp 480w" src="/wallpapers/evergreen/misty-pines-240.webp"></a></li>)"
      R"(<li data-wallpaper-id="reeds"><img src="/wallpapers/gallery/020-reeds-240.webp" srcSet="/wallpapers/gallery/020-reeds-240.webp 240w"></li>)"
      R"(<img src="/wallpapers/christmas/tree-240.webp"><meta content="/wallpapers/og.jpg"><img src="/wallpapers/ai/robot-240.webp">)";
  bothWays(Source::EinkDashboard, body,
           {"https://einkdashboard.com/wallpapers/evergreen/misty-pines.jpg",
            "https://einkdashboard.com/wallpapers/gallery/020-reeds.jpg"},
           "EinkDashboard turns gallery and evergreen thumbnails into their JPEG, once each");
}

static void testReaderBackdrop() {
  const std::string body =
      R"(<a href="/backgrounds/zc64wlfwzhogso7"><img src="https://utfs.io/f/abc"></a>)"
      R"(<a href="/backgrounds/zc64wlfwzhogso7">again</a><a href="/backgrounds/1jqkpyce5v2kp90">x</a>)"
      R"(<a href="/backgrounds/new">short</a>)";
  bothWays(Source::ReaderBackdrop, body,
           {"https://www.readerbackdrop.com/backgrounds/1jqkpyce5v2kp90",
            "https://www.readerbackdrop.com/backgrounds/zc64wlfwzhogso7"},
           "ReaderBackdrops finds each picture page once");

  const std::string page =
      R"(<script type="application/ld+json">{"@type":"ImageObject","contentUrl":"/relative.png",)"
      R"("contentUrl":"https://utfs.io/f/4SyQ4sWOHONJBxE3plJSIq2dkoTPMbLOesjDtcKZNJ79iE3F","thumbnailUrl":"https://utfs.io/f/thumb"})"
      R"({"contentUrl":"https://utfs.io/f/second"}</script>)";
  for (const size_t chunk : {page.size(), size_t(1), size_t(7)}) {
    ImageLinkFinder f;
    for (size_t i = 0; i < page.size(); i += chunk) f.feed(page.data() + i, std::min(chunk, page.size() - i));
    check(f.found() && std::strcmp(f.url(), "https://utfs.io/f/4SyQ4sWOHONJBxE3plJSIq2dkoTPMbLOesjDtcKZNJ79iE3F") == 0,
          "a picture page's first https contentUrl is the image", f.url());
  }
}

static void testPicks() {
  Rng rng;
  rng.seed(42);
  Picks p;
  for (int i = 0; i < 300; ++i) {
    char u[32];
    std::snprintf(u, sizeof(u), "https://x/%d.png", i);
    p.offer(u, rng);
    p.offer(u, rng);  // a repeat in the list is not a second chance
  }
  check(p.count == kPicks, "the store keeps five of a long list");
  check(p.seen == 300, "repeats are not counted as offers", std::to_string(p.seen));
  // A fair sample: over many runs every part of the list turns up.
  int early = 0, late = 0;
  for (int run = 0; run < 400; ++run) {
    Picks q;
    for (int i = 0; i < 100; ++i) {
      char u[32];
      std::snprintf(u, sizeof(u), "https://x/%d.png", i);
      q.offer(u, rng);
    }
    for (int k = 0; k < q.count; ++k) {
      const int n = std::atoi(std::strrchr(q.url[k], '/') + 1);
      (n < 50 ? early : late)++;
    }
  }
  check(early > 800 && late > 800, "the sample is spread over the whole list",
        std::to_string(early) + "/" + std::to_string(late));

  char out[kMaxUrl];
  int taken = 0;
  while (p.take(out, sizeof(out), rng)) ++taken;
  check(taken == kPicks && p.count == 0, "each pick is taken once, then the store is empty");
  check(!p.take(out, sizeof(out), rng), "an empty store gives nothing");
}

static void testNamesAndSniff() {
  char name[96] = {};
  check(saveName(Source::EinkWall, "https://img.einkwall.ink/wallpapers/black-and-white/rb-hf40kk27e0c3gpf.png", name,
                 sizeof(name)) &&
            std::strcmp(name, "/sleep/einkwall-rb-hf40kk27e0c3gpf.bmp") == 0,
        "E-InkWall's name", name);
  check(saveName(Source::EinkDeck,
                 "https://images.einkdeck.com/images/ad53/20260101/"
                 "transformed_3ef99ffa-5b09-4e43-9034-be16d4bba040_1767251891.png?width=480&format=jpeg",
                 name, sizeof(name)) &&
            std::strncmp(name, "/sleep/einkdeck-transformed-3ef99ffa-5b09", 41) == 0 && std::strlen(name) < 80,
        "EinkDeck's name drops the query and stays short", name);
  check(saveName(Source::ReaderBackdrop, "https://www.readerbackdrop.com/backgrounds/zc64wlfwzhogso7", name,
                 sizeof(name)) &&
            std::strcmp(name, "/sleep/readerbackdrop-zc64wlfwzhogso7.bmp") == 0,
        "ReaderBackdrops is named by its picture page", name);
  check(saveName(Source::EinkDashboard, "https://einkdashboard.com/wallpapers/gallery/020-Reeds.jpg", name,
                 sizeof(name)) &&
            std::strcmp(name, "/sleep/einkdashboard-020-reeds.bmp") == 0,
        "names are lower case", name);
  check(!saveName(Source::EinkWall, "https://x/.png", name, sizeof(name)), "no name, no file");
  check(!saveName(Source::EinkWall, "https://x/a.png", name, 10), "a name too long for the buffer is refused");

  const uint8_t png[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  const uint8_t jpg[] = {0xFF, 0xD8, 0xFF, 0xE0};
  const uint8_t webp[] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'E', 'B', 'P'};
  check(sniff(png, sizeof(png)) == ImageKind::Png, "PNG by its signature");
  check(sniff(jpg, sizeof(jpg)) == ImageKind::Jpeg, "JPEG by its signature");
  check(sniff(webp, sizeof(webp)) == ImageKind::Unknown, "WebP is not decodable");
  check(sniff(png, 3) == ImageKind::Unknown, "a short read is not a picture");
}

static void testSettings() {
  Settings s;
  check(s.enabledCount() == kSourceCount, "every source starts on");
  const char text[] = "einkwall=0\r\nreaderbackdrop=0\nfuture=1\ngarbage\neinkdeck=1";
  parseSettings(text, sizeof(text) - 1, s);
  check(!s.enabled[0] && s.enabled[1] && s.enabled[2] && !s.enabled[3], "settings read, CRLF and unknown lines too");
  char out[128];
  const size_t n = formatSettings(s, out, sizeof(out));
  check(n > 0 && std::string(out, n) == "einkwall=0\neinkdeck=1\neinkdashboard=1\nreaderbackdrop=0\n",
        "settings written", out);
  Settings back;
  parseSettings(out, n, back);
  check(std::memcmp(back.enabled, s.enabled, sizeof(s.enabled)) == 0, "settings round-trip");
  check(formatSettings(s, out, 10) == 0, "a buffer too small writes nothing");
}

static void testSources() {
  for (int i = 0; i < kSourceCount; ++i) {
    const Source s = static_cast<Source>(i);
    check(std::strncmp(listUrl(s), "https://", 8) == 0, "every list is https", listUrl(s));
    check(std::strstr(listUrl(s), "/api/") == nullptr || s == Source::EinkDeck,
          "no list reads a path a robots.txt closed", listUrl(s));
    check(std::strstr(listUrl(s), sourceHost(s)) != nullptr, "the credit names the host the list is on", sourceHost(s));
  }
}

int main() {
  testEinkWall();
  testEinkDeck();
  testEinkDashboard();
  testReaderBackdrop();
  testPicks();
  testNamesAndSniff();
  testSettings();
  testSources();
  std::printf("%d checks, %d failed\n", checks, failed);
  return failed == 0 ? 0 : 1;
}
