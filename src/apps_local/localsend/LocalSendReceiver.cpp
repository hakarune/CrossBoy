#include "LocalSendReceiver.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>
#include <new>

#include "../player/PlayerName.h"

namespace localsend {

namespace {

constexpr size_t kBufSize = 4096;                 // head, then upload copy buffer
constexpr size_t kMaxBody = 48 * 1024;            // a prepare-upload for kMaxFiles with headroom
constexpr unsigned long kIdleMs = 20000;          // a silent connection is dropped
constexpr unsigned long kBurstMs = 40;            // upload bytes handled per poll
constexpr unsigned long kProgressPaintMs = 2500;  // e-ink: a progress repaint at most this often
constexpr unsigned long kAnnounceEveryMs = 30000;

const char* reason(const int status) {
  switch (status) {
    case 100:
      return "Continue";
    case 200:
      return "OK";
    case 204:
      return "No Content";
    case 400:
      return "Bad Request";
    case 403:
      return "Forbidden";
    case 404:
      return "Not Found";
    case 409:
      return "Conflict";
    case 413:
      return "Payload Too Large";
    default:
      return "Internal Server Error";
  }
}

void randomHex(char* out, const size_t digits) {
  static constexpr char kHex[] = "0123456789abcdef";
  for (size_t i = 0; i < digits; i++) out[i] = kHex[esp_random() & 0xF];
  out[digits] = '\0';
}

}  // namespace

Receiver::Receiver() = default;
Receiver::~Receiver() { end(); }

bool Receiver::begin() {
  if (phase_ != Phase::Off) return true;
  offer_.reset(new (std::nothrow) Offer());
  buf_.reset(new (std::nothrow) char[kBufSize]);
  if (!offer_ || !buf_) {
    LOG_ERR("LSEND", "no memory for the receiver");
    end();
    return false;
  }
  alias_ = player::name();
  randomHex(fingerprint_, 32);

  server_.begin(kPort);
  server_.setNoDelay(true);
  const IPAddress group(kMulticastGroup[0], kMulticastGroup[1], kMulticastGroup[2], kMulticastGroup[3]);
  if (!udp_.beginMulticast(group, kPort)) {
    // TCP still works for a sender that scans the subnet or is given the IP.
    LOG_ERR("LSEND", "multicast join failed; discovery by scan only");
  }
  phase_ = Phase::Listening;
  announcesSent_ = 0;
  lastAnnounce_ = 0;
  announce(false);
  LOG_INF("LSEND", "LocalSend receiver up as \"%s\"", alias_.c_str());
  return true;
}

void Receiver::end() {
  if (file_) endUpload(false);
  closeConn();
  udp_.stop();
  server_.end();
  offer_.reset();
  buf_.reset();
  body_.clear();
  body_.shrink_to_fit();
  phase_ = Phase::Off;
}

void Receiver::poll() {
  if (phase_ == Phase::Off) return;
  pollUdp();
  pollTcp();
}

// --- discovery ---------------------------------------------------------------

void Receiver::announce(const bool asReply) {
  char json[320];
  const size_t n = buildInfoJson(json, sizeof(json), alias_.c_str(), fingerprint_, asReply ? 0 : 1);
  if (n == 0) return;
  const IPAddress group(kMulticastGroup[0], kMulticastGroup[1], kMulticastGroup[2], kMulticastGroup[3]);
  if (udp_.beginPacket(group, kPort)) {
    udp_.write(reinterpret_cast<const uint8_t*>(json), n);
    udp_.endPacket();
  }
  if (!asReply) {
    lastAnnounce_ = millis();
    announcesSent_++;
  }
}

void Receiver::pollUdp() {
  // A few quick announcements at start (a datagram can be lost), then a slow
  // heartbeat so a phone that opens LocalSend later still sees us without
  // having to announce itself first.
  const unsigned long gap = announcesSent_ < 3 ? 2000 : kAnnounceEveryMs;
  if (millis() - lastAnnounce_ > gap) announce(false);

  for (int i = 0; i < 4; i++) {
    const int size = udp_.parsePacket();
    if (size <= 0) return;
    char packet[768];
    const int n = udp_.read(reinterpret_cast<uint8_t*>(packet), sizeof(packet));
    if (n <= 0 || size > static_cast<int>(sizeof(packet))) continue;
    const Peer peer = parseAnnouncement(packet, static_cast<size_t>(n));
    if (shouldReply(peer, fingerprint_)) {
      LOG_DBG("LSEND", "announcement from %s", peer.alias);
      announce(true);
    }
  }
}

// --- HTTP --------------------------------------------------------------------

void Receiver::pollTcp() {
  if (connState_ == Conn::None) {
    conn_ = server_.accept();
    if (!conn_) return;
    connState_ = Conn::Head;
    bufLen_ = 0;
    lastActivity_ = millis();
  }

  if (!conn_.connected() && conn_.available() <= 0) {
    // The sender hung up: a pending offer it gave up on, or an upload cut short.
    if (connState_ == Conn::Holding) {
      LOG_DBG("LSEND", "sender withdrew the offer");
      closeConn();
      setPhase(Phase::Listening);
    } else if (connState_ == Conn::Upload) {
      endUpload(false);
      closeConn();
      fail("The sender stopped the transfer.");
    } else {
      closeConn();
    }
    return;
  }

  switch (connState_) {
    case Conn::Head:
      readHead();
      break;
    case Conn::Body:
      readBody();
      break;
    case Conn::Upload:
      readUpload();
      break;
    case Conn::Holding:
    case Conn::None:
      return;
  }
  if (connState_ != Conn::None && connState_ != Conn::Holding && millis() - lastActivity_ > kIdleMs) {
    LOG_DBG("LSEND", "connection idle, dropping");
    if (connState_ == Conn::Upload) {
      endUpload(false);
      closeConn();
      fail("The transfer stalled.");
      return;
    }
    closeConn();
  }
}

void Receiver::readHead() {
  while (conn_.available() > 0 && bufLen_ < kBufSize) {
    const int n = conn_.read(reinterpret_cast<uint8_t*>(buf_.get()) + bufLen_, kBufSize - bufLen_);
    if (n <= 0) break;
    bufLen_ += n;
    lastActivity_ = millis();
    size_t headLen = 0;
    const HeadResult r = parseHead(buf_.get(), bufLen_, request_, headLen);
    if (r == HeadResult::NeedMore) continue;
    if (r == HeadResult::Bad) {
      respond(400);
      return;
    }
    // Whatever followed the head in the same read is the start of the body.
    bufLen_ -= headLen;
    memmove(buf_.get(), buf_.get() + headLen, bufLen_);
    dispatch();
    return;
  }
  if (bufLen_ >= kBufSize) respond(400);
}

void Receiver::dispatch() {
  route_ = routeFor(request_);
  chunks_ = ChunkedDecoder{};
  bodyLeft_ = request_.hasLength ? request_.contentLength : 0;
  const bool hasBody = request_.chunked || bodyLeft_ > 0;

  switch (route_) {
    case Route::Info: {
      char json[320];
      buildInfoJson(json, sizeof(json), alias_.c_str(), fingerprint_, -1);
      respond(200, json);
      return;
    }
    case Route::Upload: {
      if (phase_ != Phase::Receiving) {
        respond(409);
        return;
      }
      int index = -1;
      const int refused = checkUpload(*offer_, sessionId_, request_.query, index);
      if (refused) {
        respond(refused);
        return;
      }
      if (conn_.remoteIP() != senderIp_) {
        respond(403);
        return;
      }
      if (!request_.chunked && !request_.hasLength) {
        respond(400);  // no framing: the end of the file would be unknowable
        return;
      }
      fileIndex_ = index;
      startUpload();
      return;
    }
    case Route::Register:
    case Route::PrepareUpload:
    case Route::Cancel:
      if (route_ == Route::PrepareUpload && phase_ != Phase::Listening && phase_ != Phase::Finished &&
          phase_ != Phase::Failed) {
        respond(409);
        return;
      }
      if (!hasBody) {
        finishBody();
        return;
      }
      if (request_.hasLength && request_.contentLength > kMaxBody) {
        respond(413);
        return;
      }
      if (request_.expectContinue) conn_.print("HTTP/1.1 100 Continue\r\n\r\n");
      body_.clear();
      connState_ = Conn::Body;
      readBody();
      return;
    case Route::Unknown:
      respond(404);
      return;
  }
}

void Receiver::readBody() {
  // Bytes already in buf_ came with the head; take them first.
  for (;;) {
    if (bufLen_ == 0) {
      if (conn_.available() <= 0) return;
      const int n = conn_.read(reinterpret_cast<uint8_t*>(buf_.get()), kBufSize);
      if (n <= 0) return;
      bufLen_ = n;
      lastActivity_ = millis();
    }
    size_t take = bufLen_;
    if (request_.chunked) {
      take = chunks_.decode(reinterpret_cast<uint8_t*>(buf_.get()), bufLen_);
      if (chunks_.failed()) {
        respond(400);
        return;
      }
    } else if (take > bodyLeft_) {
      take = bodyLeft_;
    }
    if (body_.size() + take > kMaxBody) {
      respond(413);
      return;
    }
    body_.append(buf_.get(), take);
    if (!request_.chunked) bodyLeft_ -= take;
    bufLen_ = 0;
    if (request_.chunked ? chunks_.done() : bodyLeft_ == 0) {
      finishBody();
      return;
    }
  }
}

void Receiver::finishBody() {
  switch (route_) {
    case Route::Register: {
      char json[320];
      buildInfoJson(json, sizeof(json), alias_.c_str(), fingerprint_, -1);
      respond(200, json);
      break;
    }
    case Route::Cancel: {
      char session[kTokenLen];
      if (queryParam(request_.query, "sessionId", session, sizeof(session)) && strcmp(session, sessionId_) == 0) {
        if (file_) endUpload(false);
        sessionId_[0] = '\0';
        setPhase(filesDone_ > 0 ? Phase::Finished : Phase::Listening);
        if (filesDone_ > 0) message_ = "The sender cancelled the rest.";
      }
      respond(200);
      break;
    }
    case Route::PrepareUpload: {
      const OfferResult r = parseOffer(body_.data(), body_.size(), *offer_);
      body_.clear();
      body_.shrink_to_fit();
      if (r != OfferResult::Ok) {
        respond(400);
        return;
      }
      senderIp_ = conn_.remoteIP();
      connState_ = Conn::Holding;
      received_ = 0;
      filesDone_ = 0;
      message_ = "";
      setPhase(Phase::Asking);
      LOG_INF("LSEND", "offer from %s: %d files", offer_->senderAlias, offer_->count);
      break;
    }
    default:
      respond(404);
      break;
  }
}

// --- the decision -------------------------------------------------------------

void Receiver::accept() {
  if (phase_ != Phase::Asking || connState_ != Conn::Holding) return;
  randomHex(sessionId_, kTokenLen - 1);
  for (int i = 0; i < offer_->count; i++) {
    randomHex(offer_->files[i].token, kTokenLen - 1);
    offer_->files[i].done = false;
  }
  char* json = buf_.get();  // idle while holding
  if (buildOfferResponse(json, kBufSize, sessionId_, *offer_) == 0) {
    respond(500);
    setPhase(Phase::Listening);
    return;
  }
  respond(200, json);
  setPhase(Phase::Receiving);
}

void Receiver::decline() {
  if (phase_ != Phase::Asking) return;
  if (connState_ == Conn::Holding) respond(403);
  setPhase(Phase::Listening);
}

void Receiver::dismiss() {
  if (phase_ == Phase::Finished || phase_ == Phase::Failed) setPhase(Phase::Listening);
}

// --- uploads ------------------------------------------------------------------

void Receiver::startUpload() {
  const IncomingFile& f = offer_->files[fileIndex_];
  const char* folder = folderFor(f.name);
  if (*folder) Storage.mkdir(folder);
  for (int n = 0; n < 100; n++) {
    destinationPath(f.name, n, filePath_, sizeof(filePath_));
    if (!Storage.exists(filePath_)) break;
  }
  file_.reset(new (std::nothrow) HalFile());
  if (!file_ || !Storage.openFileForWrite("LSEND", filePath_, *file_)) {
    file_.reset();
    respond(500);
    fail("Could not write to the SD card.");
    return;
  }
  fileWritten_ = 0;
  if (request_.expectContinue) conn_.print("HTTP/1.1 100 Continue\r\n\r\n");
  connState_ = Conn::Upload;
  repaint_ = true;
  LOG_INF("LSEND", "receiving %s", filePath_);
  readUpload();
}

void Receiver::readUpload() {
  const unsigned long start = millis();
  for (;;) {
    if (bufLen_ == 0 && !request_.chunked && bodyLeft_ == 0) {  // an empty file, or every byte in
      endUpload(true);
      respond(200);
      return;
    }
    if (bufLen_ == 0) {
      if (conn_.available() <= 0) break;
      const int n = conn_.read(reinterpret_cast<uint8_t*>(buf_.get()), kBufSize);
      if (n <= 0) break;
      bufLen_ = n;
      lastActivity_ = millis();
    }
    size_t take = bufLen_;
    if (request_.chunked) {
      take = chunks_.decode(reinterpret_cast<uint8_t*>(buf_.get()), bufLen_);
      if (chunks_.failed()) {
        endUpload(false);
        respond(400);
        fail("The upload was malformed.");
        return;
      }
    } else if (take > bodyLeft_) {
      take = bodyLeft_;
    }
    if (take > 0 && file_->write(buf_.get(), take) != take) {
      endUpload(false);
      respond(500);
      fail("The SD card is full or failed.");
      return;
    }
    fileWritten_ += take;
    received_ += take;
    if (!request_.chunked) bodyLeft_ -= take;
    bufLen_ = 0;
    if (request_.chunked && chunks_.done()) {
      endUpload(true);
      respond(200);
      return;
    }
    if (millis() - start > kBurstMs) break;
  }
  if (millis() - lastProgressPaint_ > kProgressPaintMs) {
    lastProgressPaint_ = millis();
    repaint_ = true;
  }
}

void Receiver::endUpload(const bool ok) {
  if (!file_) return;
  file_->close();
  file_.reset();
  if (!ok) {
    Storage.remove(filePath_);
    LOG_DBG("LSEND", "removed partial %s", filePath_);
    return;
  }
  offer_->files[fileIndex_].done = true;
  filesDone_++;
  repaint_ = true;
  int open = 0;
  for (int i = 0; i < offer_->count; i++) open += offer_->files[i].done ? 0 : 1;
  if (open == 0) {
    sessionId_[0] = '\0';
    setPhase(Phase::Finished);
  }
}

// --- plumbing -----------------------------------------------------------------

void Receiver::respond(const int status, const char* json) {
  if (conn_) {
    const size_t len = json ? strlen(json) : 0;
    char head[192];
    snprintf(head, sizeof(head),
             "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
             status, reason(status), static_cast<unsigned>(len));
    conn_.print(head);
    if (len) conn_.write(reinterpret_cast<const uint8_t*>(json), len);
    conn_.clear();  // drop unread request bytes we chose not to consume
  }
  closeConn();
}

void Receiver::closeConn() {
  if (conn_) conn_.stop();
  conn_ = NetworkClient();
  connState_ = Conn::None;
  bufLen_ = 0;
}

void Receiver::fail(const char* why) {
  message_ = why;
  sessionId_[0] = '\0';
  setPhase(Phase::Failed);
}

void Receiver::setPhase(const Phase p) {
  if (phase_ == p) return;
  phase_ = p;
  repaint_ = true;
}

const char* Receiver::currentName() const {
  if (!offer_ || fileIndex_ < 0 || fileIndex_ >= offer_->count) return "";
  return offer_->files[fileIndex_].name;
}

bool Receiver::takeRepaint() {
  const bool r = repaint_;
  repaint_ = false;
  return r;
}

}  // namespace localsend
