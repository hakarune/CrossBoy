// LocalSend protocol core: discovery JSON, HTTP heads, chunked bodies, offers,
// upload checks and where files land. See src/apps_local/localsend/.
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/localsend/LocalSendCore.h"

using namespace localsend;

static int checks = 0;
static int failed = 0;

static void check(bool ok, const char* what, int line) {
  checks++;
  if (!ok) {
    failed++;
    printf("FAIL line %d: %s\n", line, what);
  }
}
static void checkStr(const char* actual, const char* expected, const char* what, int line) {
  checks++;
  if (strcmp(actual, expected) != 0) {
    failed++;
    printf("FAIL line %d: %s: got \"%s\", want \"%s\"\n", line, what, actual, expected);
  }
}
#define CHECK(c) check((c), #c, __LINE__)
#define CHECK_STR(a, e) checkStr((a), (e), #a, __LINE__)

static HeadResult head(const std::string& text, Request& req, size_t& headLen) {
  return parseHead(text.data(), text.size(), req, headLen);
}

static void testInfoJson() {
  char buf[512];
  size_t n = buildInfoJson(buf, sizeof(buf), "SPIKY GRIM BEARD", "abc123", 1);
  CHECK(n > 0);
  CHECK(strstr(buf, "\"alias\":\"SPIKY GRIM BEARD\"") != nullptr);
  CHECK(strstr(buf, "\"protocol\":\"http\"") != nullptr);
  CHECK(strstr(buf, "\"port\":53317") != nullptr);
  CHECK(strstr(buf, "\"announce\":true") != nullptr);
  CHECK(strstr(buf, "\"fingerprint\":\"abc123\"") != nullptr);

  n = buildInfoJson(buf, sizeof(buf), "A", "f", 0);
  CHECK(strstr(buf, "\"announce\":false") != nullptr);
  n = buildInfoJson(buf, sizeof(buf), "A", "f", -1);
  CHECK(strstr(buf, "announce") == nullptr);

  // Quotes in an alias are escaped, not passed through.
  n = buildInfoJson(buf, sizeof(buf), "a\"b", "f", -1);
  CHECK(strstr(buf, "a\\\"b") != nullptr);

  // Too small a buffer writes nothing rather than half a document.
  char tiny[20];
  CHECK(buildInfoJson(tiny, sizeof(tiny), "A", "f", 1) == 0);
}

static void testAnnouncement() {
  const char* phone =
      "{\"alias\":\"Nice Orange\",\"version\":\"2.0\",\"deviceModel\":\"Samsung\",\"deviceType\":\"mobile\","
      "\"fingerprint\":\"random string\",\"port\":53317,\"protocol\":\"https\",\"download\":true,\"announce\":true}";
  Peer p = parseAnnouncement(phone, strlen(phone));
  CHECK(p.valid);
  CHECK(p.announce);
  CHECK_STR(p.alias, "Nice Orange");
  CHECK_STR(p.fingerprint, "random string");
  CHECK(shouldReply(p, "ours"));
  CHECK(!shouldReply(p, "random string"));  // our own echo

  const char* reply = "{\"alias\":\"X\",\"fingerprint\":\"z\",\"announce\":false}";
  p = parseAnnouncement(reply, strlen(reply));
  CHECK(p.valid);
  CHECK(!shouldReply(p, "ours"));  // never answer an answer

  const char* v1 = "{\"alias\":\"Old\",\"fingerprint\":\"q\",\"announcement\":true}";
  p = parseAnnouncement(v1, strlen(v1));
  CHECK(p.valid && p.announce);

  CHECK(!parseAnnouncement("not json", 8).valid);
  CHECK(!parseAnnouncement("[1,2]", 5).valid);
  CHECK(!parseAnnouncement("{\"alias\":\"x\"}", 13).valid);  // no fingerprint
  // Datagram length is honoured: trailing garbage past it is never read.
  const char* cut = "{\"fingerprint\":\"a\"}GARBAGE";
  CHECK(parseAnnouncement(cut, 19).valid);
}

static void testHead() {
  Request req;
  size_t hl = 0;
  std::string r =
      "POST /api/localsend/v2/upload?sessionId=s1&fileId=f%201&token=t HTTP/1.1\r\n"
      "Host: 10.0.0.5:53317\r\nContent-Type: application/octet-stream\r\ncontent-length: 1234\r\n\r\nBODY";
  CHECK(head(r, req, hl) == HeadResult::Done);
  CHECK(hl == r.size() - 4);
  CHECK(req.method == Method::Post);
  CHECK_STR(req.path, "/api/localsend/v2/upload");
  CHECK_STR(req.query, "sessionId=s1&fileId=f%201&token=t");
  CHECK(req.hasLength && req.contentLength == 1234);
  CHECK(!req.chunked);
  CHECK(routeFor(req) == Route::Upload);

  char v[48];
  CHECK(queryParam(req.query, "fileId", v, sizeof(v)));
  CHECK_STR(v, "f 1");
  CHECK(queryParam(req.query, "token", v, sizeof(v)));
  CHECK_STR(v, "t");
  CHECK(!queryParam(req.query, "token2", v, sizeof(v)));
  CHECK(!queryParam(req.query, "sessionI", v, sizeof(v)));  // prefix is not a match
  char small[2];
  CHECK(!queryParam("a=abc", "a", small, sizeof(small)));

  // Incomplete head.
  CHECK(head("POST /x HTTP/1.1\r\nHost: a\r\n", req, hl) == HeadResult::NeedMore);

  // Chunked wins over Content-Length; Expect is noticed.
  r = "POST /api/localsend/v2/upload HTTP/1.1\r\nTransfer-Encoding: Chunked\r\nContent-Length: 5\r\n"
      "Expect: 100-continue\r\n\r\n";
  CHECK(head(r, req, hl) == HeadResult::Done);
  CHECK(req.chunked && !req.hasLength && req.expectContinue);

  // Routes.
  CHECK(head("GET /api/localsend/v2/info HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::Info);
  CHECK(head("GET /api/localsend/v2/register HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::Unknown);  // register is POST only
  CHECK(head("POST /api/localsend/v2/register HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::Register);
  CHECK(head("POST /api/localsend/v2/prepare-upload?pin=1 HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::PrepareUpload);
  CHECK(head("POST /api/localsend/v2/cancel?sessionId=x HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::Cancel);
  CHECK(head("POST /api/localsend/v1/send-request HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::Unknown);
  CHECK(head("GET / HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Done);
  CHECK(routeFor(req) == Route::Unknown);

  // Malformed.
  CHECK(head("GARBAGE\r\n\r\n", req, hl) == HeadResult::Bad);
  CHECK(head("GET nope HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Bad);
  CHECK(head("GET / FTP/1.0\r\n\r\n", req, hl) == HeadResult::Bad);
  CHECK(head("POST / HTTP/1.1\r\nContent-Length: abc\r\n\r\n", req, hl) == HeadResult::Bad);
  CHECK(head("POST / HTTP/1.1\r\nContent-Length: 99999999999\r\n\r\n", req, hl) == HeadResult::Bad);
  CHECK(head("GET /" + std::string(100, 'a') + " HTTP/1.1\r\n\r\n", req, hl) == HeadResult::Bad);
}

static std::string decodeAll(const std::string& wire, size_t step, ChunkedDecoder& d) {
  std::string out;
  for (size_t i = 0; i < wire.size(); i += step) {
    std::string piece = wire.substr(i, step);
    size_t n = d.decode(reinterpret_cast<uint8_t*>(&piece[0]), piece.size());
    out.append(piece.data(), n);
  }
  return out;
}

static void testChunked() {
  const std::string wire = "5\r\nhello\r\n7;ext=1\r\n, world\r\n0\r\nX-Trailer: y\r\n\r\n";
  // Every split point, including a chunk header cut in half.
  for (size_t step = 1; step <= wire.size(); step++) {
    ChunkedDecoder d;
    std::string out = decodeAll(wire, step, d);
    check(out == "hello, world" && d.done() && !d.failed(), "chunked decode at step", static_cast<int>(step));
  }
  {
    ChunkedDecoder d;
    std::string out = decodeAll("A\r\n0123456789\r\n0\r\n\r\n", 64, d);
    CHECK(out == "0123456789" && d.done());
  }
  {
    ChunkedDecoder d;
    decodeAll("zz\r\n", 64, d);
    CHECK(d.failed());
  }
  {
    ChunkedDecoder d;
    decodeAll("3\r\nabcX", 64, d);  // missing CRLF after data
    CHECK(d.failed());
  }
  {
    ChunkedDecoder d;
    decodeAll("123456789\r\n", 64, d);  // size wider than 32 bits
    CHECK(d.failed());
  }
  {
    ChunkedDecoder d;
    std::string out = decodeAll("3\r\nabc\r\n", 64, d);
    CHECK(out == "abc" && !d.done() && !d.failed());  // still waiting for more
  }
}

static void testOfferFull() {
  std::string body =
      "{\"info\":{\"alias\":\"Nice Orange\",\"version\":\"2.0\",\"deviceModel\":null,\"deviceType\":\"mobile\","
      "\"fingerprint\":\"fp\",\"port\":53317,\"protocol\":\"https\",\"download\":false},"
      "\"files\":{"
      "\"id1\":{\"id\":\"id1\",\"fileName\":\"Moby Dick.epub\",\"size\":324242,\"fileType\":\"application/epub+zip\","
      "\"sha256\":null,\"preview\":null},"
      "\"id2\":{\"id\":\"id2\",\"fileName\":\"roms/Tetris.GB\",\"size\":5000000000,\"fileType\":\"x\","
      "\"preview\":\"" +
      std::string(2000, 'p') + "\",\"metadata\":{\"modified\":\"2021-01-01T12:34:56Z\"}}}}";
  static Offer offer;
  CHECK(parseOffer(body.data(), body.size(), offer) == OfferResult::Ok);
  CHECK_STR(offer.senderAlias, "Nice Orange");
  CHECK(offer.count == 2);
  CHECK(offer.skipped == 0);
  CHECK_STR(offer.files[0].id, "id1");
  CHECK_STR(offer.files[0].name, "Moby Dick.epub");
  CHECK(offer.files[0].size == 324242);
  CHECK_STR(offer.files[1].name, "Tetris.GB");  // folder part dropped
  CHECK(offer.files[1].size == 5000000000ULL);  // past 4 GB survives
  CHECK(offer.totalBytes == 324242ULL + 5000000000ULL);

  // Response carries a token per file under the file's id.
  strcpy(offer.files[0].token, "aaaa");
  strcpy(offer.files[1].token, "bbbb");
  char out[512];
  CHECK(buildOfferResponse(out, sizeof(out), "sess", offer) > 0);
  CHECK_STR(out, "{\"sessionId\":\"sess\",\"files\":{\"id1\":\"aaaa\",\"id2\":\"bbbb\"}}");

  // Upload checks.
  int idx = -1;
  CHECK(checkUpload(offer, "sess", "sessionId=sess&fileId=id2&token=bbbb", idx) == 0 && idx == 1);
  CHECK(checkUpload(offer, "sess", "sessionId=sess&fileId=id2&token=aaaa", idx) == 403);
  CHECK(checkUpload(offer, "sess", "sessionId=other&fileId=id2&token=bbbb", idx) == 403);
  CHECK(checkUpload(offer, "sess", "sessionId=sess&fileId=nope&token=bbbb", idx) == 403);
  CHECK(checkUpload(offer, "sess", "sessionId=sess&fileId=id2", idx) == 400);
  CHECK(checkUpload(offer, "", "sessionId=&fileId=id2&token=bbbb", idx) == 403);

  // Bad bodies.
  CHECK(parseOffer("{", 1, offer) == OfferResult::BadJson);
  CHECK(parseOffer("{\"info\":{}}", 11, offer) == OfferResult::BadJson);
  CHECK(parseOffer("{\"files\":{}}", 12, offer) == OfferResult::NoFiles);
}

static void testOfferOverflow() {
  std::string body = "{\"info\":{\"alias\":\"Bulk\"},\"files\":{";
  for (int i = 0; i < kMaxFiles + 5; i++) {
    if (i) body += ",";
    char entry[128];
    snprintf(entry, sizeof(entry), "\"f%d\":{\"id\":\"f%d\",\"fileName\":\"b%d.txt\",\"size\":10}", i, i, i);
    body += entry;
  }
  body += "}}";
  static Offer offer;
  CHECK(parseOffer(body.data(), body.size(), offer) == OfferResult::Ok);
  CHECK(offer.count == kMaxFiles);
  CHECK(offer.skipped == 5);
  CHECK(offer.totalBytes == 10ULL * kMaxFiles);
}

static void testNames() {
  char out[kNameLen];
  sanitizeName("book.epub", out, sizeof(out));
  CHECK_STR(out, "book.epub");
  sanitizeName("../../etc/passwd", out, sizeof(out));
  CHECK_STR(out, "passwd");
  sanitizeName("C:\\Users\\me\\a:b*c?.txt", out, sizeof(out));
  CHECK_STR(out, "a_b_c_.txt");
  sanitizeName("..hidden", out, sizeof(out));
  CHECK_STR(out, "hidden");
  sanitizeName("trailing. . ", out, sizeof(out));
  CHECK_STR(out, "trailing");
  sanitizeName("", out, sizeof(out));
  CHECK_STR(out, "file");
  sanitizeName("dir/", out, sizeof(out));
  CHECK_STR(out, "file");
  sanitizeName("tab\there", out, sizeof(out));
  CHECK_STR(out, "tab_here");

  // Too long keeps the extension and never splits a UTF-8 sequence.
  char small[12];
  sanitizeName("abcdefghijklmnop.epub", small, sizeof(small));
  CHECK_STR(small, "abcdef.epub");
  sanitizeName("ab\xC3\xA9\xC3\xA9\xC3\xA9.epub", small, sizeof(small));  // abeee.epub, 2-byte e's
  CHECK_STR(small, "ab\xC3\xA9\xC3\xA9.epub");
  char odd[11];  // stem room is 5 bytes, which would end mid-character
  sanitizeName("ab\xC3\xA9\xC3\xA9\xC3\xA9.epub", odd, sizeof(odd));
  CHECK_STR(odd, "ab\xC3\xA9.epub");

  CHECK_STR(folderFor("Tetris.gb"), "/Games/GB");
  CHECK_STR(folderFor("Zelda.GBC"), "/Games/GB");
  CHECK_STR(folderFor("book.epub"), "");
  CHECK_STR(folderFor("gb"), "");
  CHECK_STR(folderFor("x.gba"), "");

  char path[160];
  destinationPath("book.epub", 0, path, sizeof(path));
  CHECK_STR(path, "/book.epub");
  destinationPath("book.epub", 2, path, sizeof(path));
  CHECK_STR(path, "/book (2).epub");
  destinationPath("Tetris.gb", 0, path, sizeof(path));
  CHECK_STR(path, "/Games/GB/Tetris.gb");
  destinationPath("Tetris.gb", 1, path, sizeof(path));
  CHECK_STR(path, "/Games/GB/Tetris (1).gb");
  destinationPath("README", 1, path, sizeof(path));
  CHECK_STR(path, "/README (1)");

  char b[16];
  formatBytes(512, b, sizeof(b));
  CHECK_STR(b, "512 B");
  formatBytes(2048, b, sizeof(b));
  CHECK_STR(b, "2 KB");
  formatBytes(1536ULL * 1024, b, sizeof(b));
  CHECK_STR(b, "1.5 MB");
  formatBytes(5000000000ULL, b, sizeof(b));
  CHECK_STR(b, "4768.4 MB");
}

int main() {
  testInfoJson();
  testAnnouncement();
  testHead();
  testChunked();
  testOfferFull();
  testOfferOverflow();
  testNames();
  printf("localsend core: %d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
