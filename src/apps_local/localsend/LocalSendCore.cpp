#include "LocalSendCore.h"

#include <ArduinoJson.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace localsend {

namespace {

void copyString(char* out, size_t capacity, const char* in) {
  if (capacity == 0) return;
  if (!in) in = "";
  size_t n = strlen(in);
  if (n >= capacity) n = capacity - 1;
  memcpy(out, in, n);
  out[n] = '\0';
}

bool equalsIgnoreCase(const char* a, size_t aLen, const char* b) {
  const size_t bLen = strlen(b);
  if (aLen != bLen) return false;
  for (size_t i = 0; i < aLen; i++) {
    if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) return false;
  }
  return true;
}

// Whether `needle` occurs in the `length` bytes at `hay`, ignoring case.
bool containsIgnoreCase(const char* hay, size_t length, const char* needle) {
  const size_t n = strlen(needle);
  for (size_t i = 0; i + n <= length; i++) {
    if (equalsIgnoreCase(hay + i, n, needle)) return true;
  }
  return false;
}

int hexValue(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

const char* extensionOf(const char* name) {
  const char* dot = strrchr(name, '.');
  return (dot && dot != name) ? dot : nullptr;
}

}  // namespace

// --- discovery ---------------------------------------------------------------

size_t buildInfoJson(char* out, size_t capacity, const char* alias, const char* fingerprint, const int announce) {
  JsonDocument doc;
  doc["alias"] = alias;
  doc["version"] = "2.1";
  doc["deviceModel"] = "CrossRetro";
  doc["deviceType"] = "headless";
  doc["fingerprint"] = fingerprint;
  doc["port"] = kPort;
  doc["protocol"] = "http";
  doc["download"] = false;
  if (announce >= 0) doc["announce"] = announce > 0;
  if (measureJson(doc) + 1 > capacity) return 0;
  return serializeJson(doc, out, capacity);
}

Peer parseAnnouncement(const char* data, const size_t length) {
  Peer peer;
  JsonDocument doc;
  if (deserializeJson(doc, data, length) != DeserializationError::Ok) return peer;
  if (!doc.is<JsonObject>()) return peer;
  const char* fingerprint = doc["fingerprint"];
  if (!fingerprint || !*fingerprint) return peer;
  copyString(peer.fingerprint, sizeof(peer.fingerprint), fingerprint);
  copyString(peer.alias, sizeof(peer.alias), doc["alias"] | "");
  // v1 senders have no announce field and called it "announcement".
  peer.announce = doc["announce"].is<bool>() ? doc["announce"].as<bool>() : (doc["announcement"] | false);
  peer.valid = true;
  return peer;
}

bool shouldReply(const Peer& peer, const char* ownFingerprint) {
  return peer.valid && peer.announce && strcmp(peer.fingerprint, ownFingerprint) != 0;
}

// --- HTTP --------------------------------------------------------------------

HeadResult parseHead(const char* buffer, const size_t length, Request& request, size_t& headLength) {
  request = Request{};
  size_t end = 0;
  bool found = false;
  for (size_t i = 0; i + 3 < length; i++) {
    if (buffer[i] == '\r' && buffer[i + 1] == '\n' && buffer[i + 2] == '\r' && buffer[i + 3] == '\n') {
      end = i;
      found = true;
      break;
    }
  }
  if (!found) return HeadResult::NeedMore;
  headLength = end + 4;

  // Request line: METHOD SP target SP HTTP/x.y
  const char* line = buffer;
  const char* lineEnd = static_cast<const char*>(memchr(line, '\r', end + 1));
  const char* sp1 = static_cast<const char*>(memchr(line, ' ', lineEnd - line));
  if (!sp1) return HeadResult::Bad;
  const char* target = sp1 + 1;
  const char* sp2 = static_cast<const char*>(memchr(target, ' ', lineEnd - target));
  if (!sp2 || sp2 == target || *target != '/') return HeadResult::Bad;
  if (lineEnd - sp2 < 6 || strncmp(sp2 + 1, "HTTP/", 5) != 0) return HeadResult::Bad;

  const size_t methodLen = sp1 - line;
  if (methodLen == 3 && strncmp(line, "GET", 3) == 0) {
    request.method = Method::Get;
  } else if (methodLen == 4 && strncmp(line, "POST", 4) == 0) {
    request.method = Method::Post;
  }

  const char* q = static_cast<const char*>(memchr(target, '?', sp2 - target));
  const char* pathEnd = q ? q : sp2;
  const size_t pathLen = pathEnd - target;
  if (pathLen >= sizeof(request.path)) return HeadResult::Bad;
  memcpy(request.path, target, pathLen);
  request.path[pathLen] = '\0';
  if (q) {
    const size_t queryLen = sp2 - (q + 1);
    if (queryLen >= sizeof(request.query)) return HeadResult::Bad;
    memcpy(request.query, q + 1, queryLen);
    request.query[queryLen] = '\0';
  }

  // Header lines.
  const char* p = lineEnd + 2;
  const char* headEnd = buffer + end;
  while (p < headEnd) {
    const char* eol = static_cast<const char*>(memchr(p, '\r', headEnd - p + 1));
    if (!eol) eol = headEnd;
    const char* colon = static_cast<const char*>(memchr(p, ':', eol - p));
    if (colon) {
      const char* value = colon + 1;
      while (value < eol && (*value == ' ' || *value == '\t')) value++;
      const size_t nameLen = colon - p;
      const size_t valueLen = eol - value;
      if (equalsIgnoreCase(p, nameLen, "content-length")) {
        char digits[16] = {};
        if (valueLen == 0 || valueLen >= sizeof(digits)) return HeadResult::Bad;
        memcpy(digits, value, valueLen);
        char* stop = nullptr;
        const unsigned long long n = strtoull(digits, &stop, 10);
        while (*stop == ' ') stop++;
        if (*stop != '\0' || !isdigit(static_cast<unsigned char>(digits[0])) || n > 0xFFFFFFFFULL) {
          return HeadResult::Bad;
        }
        request.contentLength = static_cast<uint32_t>(n);
        request.hasLength = true;
      } else if (equalsIgnoreCase(p, nameLen, "transfer-encoding")) {
        request.chunked = containsIgnoreCase(value, valueLen, "chunked");
      } else if (equalsIgnoreCase(p, nameLen, "expect")) {
        request.expectContinue = containsIgnoreCase(value, valueLen, "100-continue");
      }
    }
    p = eol + 2;
  }
  // RFC 9112: chunked wins over a Content-Length sent alongside it.
  if (request.chunked) request.hasLength = false;
  return HeadResult::Done;
}

Route routeFor(const Request& request) {
  static constexpr char kPrefix[] = "/api/localsend/v2/";
  if (strncmp(request.path, kPrefix, sizeof(kPrefix) - 1) != 0) return Route::Unknown;
  const char* name = request.path + sizeof(kPrefix) - 1;
  if (strcmp(name, "info") == 0) return Route::Info;
  if (request.method != Method::Post) return Route::Unknown;
  if (strcmp(name, "register") == 0) return Route::Register;
  if (strcmp(name, "prepare-upload") == 0) return Route::PrepareUpload;
  if (strcmp(name, "upload") == 0) return Route::Upload;
  if (strcmp(name, "cancel") == 0) return Route::Cancel;
  return Route::Unknown;
}

bool queryParam(const char* query, const char* key, char* out, const size_t capacity) {
  if (!query || capacity == 0) return false;
  const size_t keyLen = strlen(key);
  const char* p = query;
  while (*p) {
    const char* amp = strchr(p, '&');
    const char* segEnd = amp ? amp : p + strlen(p);
    const char* eq = static_cast<const char*>(memchr(p, '=', segEnd - p));
    if (eq && static_cast<size_t>(eq - p) == keyLen && strncmp(p, key, keyLen) == 0) {
      size_t n = 0;
      for (const char* v = eq + 1; v < segEnd; v++) {
        char c = *v;
        if (c == '+') {
          c = ' ';
        } else if (c == '%' && segEnd - v >= 3 && hexValue(v[1]) >= 0 && hexValue(v[2]) >= 0) {
          c = static_cast<char>(hexValue(v[1]) * 16 + hexValue(v[2]));
          v += 2;
        }
        if (n + 1 >= capacity) return false;
        out[n++] = c;
      }
      out[n] = '\0';
      return true;
    }
    if (!amp) break;
    p = amp + 1;
  }
  return false;
}

size_t ChunkedDecoder::decode(uint8_t* data, const size_t length) {
  size_t w = 0;
  size_t r = 0;
  auto endSizeLine = [this] {
    if (sizeDigits_ == 0) {
      state_ = State::Failed;
    } else if (remaining_ == 0) {
      state_ = State::Trailer;
      trailerLineEmpty_ = true;
    } else {
      state_ = State::Data;
    }
  };
  while (r < length && state_ != State::Done && state_ != State::Failed) {
    const uint8_t c = data[r];
    switch (state_) {
      case State::Size: {
        const int v = hexValue(static_cast<char>(c));
        if (v >= 0) {
          if (++sizeDigits_ > 8) {
            state_ = State::Failed;
            break;
          }
          remaining_ = remaining_ * 16 + v;
        } else if (c == ';' || c == ' ' || c == '\t') {
          state_ = State::SizeExt;
        } else if (c == '\r') {
          state_ = State::SizeLf;
        } else if (c == '\n') {
          endSizeLine();
        } else {
          state_ = State::Failed;
        }
        r++;
        break;
      }
      case State::SizeExt:
        if (c == '\r') {
          state_ = State::SizeLf;
        } else if (c == '\n') {
          endSizeLine();
        }
        r++;
        break;
      case State::SizeLf:
        if (c == '\n') {
          endSizeLine();
        } else {
          state_ = State::Failed;
        }
        r++;
        break;
      case State::Data: {
        size_t n = length - r;
        if (n > remaining_) n = remaining_;
        if (w != r) memmove(data + w, data + r, n);
        w += n;
        r += n;
        remaining_ -= static_cast<uint32_t>(n);
        if (remaining_ == 0) state_ = State::DataCr;
        break;
      }
      case State::DataCr:
        if (c == '\r') {
          state_ = State::DataLf;
        } else if (c == '\n') {
          state_ = State::Size;
          sizeDigits_ = 0;
        } else {
          state_ = State::Failed;
        }
        r++;
        break;
      case State::DataLf:
        if (c == '\n') {
          state_ = State::Size;
          sizeDigits_ = 0;
        } else {
          state_ = State::Failed;
        }
        r++;
        break;
      case State::Trailer:
        if (c == '\r') {
          state_ = State::TrailerLf;
        } else if (c == '\n') {
          if (trailerLineEmpty_) {
            state_ = State::Done;
          } else {
            trailerLineEmpty_ = true;
          }
        } else {
          trailerLineEmpty_ = false;
        }
        r++;
        break;
      case State::TrailerLf:
        if (c != '\n') {
          state_ = State::Failed;
        } else if (trailerLineEmpty_) {
          state_ = State::Done;
        } else {
          trailerLineEmpty_ = true;
          state_ = State::Trailer;
        }
        r++;
        break;
      case State::Done:
      case State::Failed:
        break;
    }
  }
  return w;
}

// --- the offer ----------------------------------------------------------------

OfferResult parseOffer(const char* body, const size_t length, Offer& offer) {
  offer = Offer{};
  JsonDocument filter;
  filter["info"]["alias"] = true;
  JsonObject fileFilter = filter["files"]["*"].to<JsonObject>();
  fileFilter["id"] = true;
  fileFilter["fileName"] = true;
  fileFilter["size"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, body, length, DeserializationOption::Filter(filter)) != DeserializationError::Ok) {
    return OfferResult::BadJson;
  }
  JsonObject files = doc["files"];
  if (files.isNull()) return OfferResult::BadJson;
  copyString(offer.senderAlias, sizeof(offer.senderAlias), doc["info"]["alias"] | "");

  for (JsonPair pair : files) {
    JsonObject f = pair.value();
    // The map key is the id; the object repeats it. Trust the key, which is
    // what the sender will put in the upload's fileId.
    const char* id = pair.key().c_str();
    if (f.isNull() || !id || !*id || strlen(id) >= kIdLen) continue;
    if (offer.count >= kMaxFiles) {
      offer.skipped++;
      continue;
    }
    IncomingFile& file = offer.files[offer.count];
    copyString(file.id, sizeof(file.id), id);
    sanitizeName(f["fileName"] | "", file.name, sizeof(file.name));
    file.size = f["size"] | static_cast<uint64_t>(0);
    offer.totalBytes += file.size;
    offer.count++;
  }
  if (offer.count == 0) return OfferResult::NoFiles;
  return OfferResult::Ok;
}

size_t buildOfferResponse(char* out, const size_t capacity, const char* sessionId, const Offer& offer) {
  JsonDocument doc;
  doc["sessionId"] = sessionId;
  JsonObject files = doc["files"].to<JsonObject>();
  for (int i = 0; i < offer.count; i++) files[offer.files[i].id] = offer.files[i].token;
  if (measureJson(doc) + 1 > capacity) return 0;
  return serializeJson(doc, out, capacity);
}

int checkUpload(const Offer& offer, const char* sessionId, const char* query, int& index) {
  char session[kIdLen];
  char fileId[kIdLen];
  char token[kTokenLen];
  if (!queryParam(query, "sessionId", session, sizeof(session)) ||
      !queryParam(query, "fileId", fileId, sizeof(fileId)) || !queryParam(query, "token", token, sizeof(token))) {
    return 400;
  }
  if (!sessionId || !*sessionId || strcmp(session, sessionId) != 0) return 403;
  for (int i = 0; i < offer.count; i++) {
    if (strcmp(offer.files[i].id, fileId) != 0) continue;
    if (strcmp(offer.files[i].token, token) != 0) return 403;
    index = i;
    return 0;
  }
  return 403;
}

// --- where it lands -----------------------------------------------------------

void sanitizeName(const char* in, char* out, const size_t capacity) {
  if (capacity == 0) return;
  if (!in) in = "";
  const char* base = in;
  for (const char* p = in; *p; p++) {
    if (*p == '/' || *p == '\\') base = p + 1;
  }
  while (*base == '.' || *base == ' ') base++;

  // Clean into a scratch buffer as long as the input, then fit it.
  const size_t inLen = strlen(base);
  char cleaned[512];
  size_t len = 0;
  for (size_t i = 0; i < inLen && len + 1 < sizeof(cleaned); i++) {
    const unsigned char c = static_cast<unsigned char>(base[i]);
    const bool bad = c < 0x20 || c == 0x7F || strchr("\\/:*?\"<>|", c) != nullptr;
    cleaned[len++] = bad ? '_' : static_cast<char>(c);
  }
  while (len > 0 && (cleaned[len - 1] == '.' || cleaned[len - 1] == ' ')) len--;
  cleaned[len] = '\0';
  if (len == 0) {
    copyString(out, capacity, "file");
    return;
  }
  if (len < capacity) {
    memcpy(out, cleaned, len + 1);
    return;
  }

  // Too long: keep the extension, cut the stem on a UTF-8 boundary.
  const char* ext = extensionOf(cleaned);
  size_t extLen = ext ? strlen(ext) : 0;
  if (extLen > 10 || extLen + 1 >= capacity) extLen = 0;
  size_t stem = capacity - 1 - extLen;
  while (stem > 0 && (static_cast<unsigned char>(cleaned[stem]) & 0xC0) == 0x80) stem--;
  memcpy(out, cleaned, stem);
  memcpy(out + stem, cleaned + len - extLen, extLen);
  out[stem + extLen] = '\0';
}

const char* folderFor(const char* name) {
  const char* ext = extensionOf(name);
  if (ext) {
    const size_t len = strlen(ext);
    if (equalsIgnoreCase(ext, len, ".gb") || equalsIgnoreCase(ext, len, ".gbc")) return "/Games/GB";
  }
  return "";
}

void destinationPath(const char* name, const int n, char* out, const size_t capacity) {
  const char* folder = folderFor(name);
  if (n <= 0) {
    snprintf(out, capacity, "%s/%s", folder, name);
    return;
  }
  const char* ext = extensionOf(name);
  const int stemLen = static_cast<int>(ext ? ext - name : strlen(name));
  snprintf(out, capacity, "%s/%.*s (%d)%s", folder, stemLen, name, n, ext ? ext : "");
}

void formatBytes(const uint64_t bytes, char* out, const size_t capacity) {
  if (bytes < 1024) {
    snprintf(out, capacity, "%u B", static_cast<unsigned>(bytes));
  } else if (bytes < 1024ULL * 1024) {
    snprintf(out, capacity, "%u KB", static_cast<unsigned>((bytes + 512) / 1024));
  } else {
    const uint64_t tenths = (bytes * 10 + 512 * 1024) / (1024 * 1024);
    snprintf(out, capacity, "%u.%u MB", static_cast<unsigned>(tenths / 10), static_cast<unsigned>(tenths % 10));
  }
}

}  // namespace localsend
