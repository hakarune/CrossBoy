#pragma once

// LocalSend v2, receive only, over plain HTTP.
//
// Why HTTP and not HTTPS: the protocol lets each device say which scheme it
// serves (`protocol` in its announcement), and senders connect with the scheme
// the receiver announced. So a receiver that never terminates TLS is a
// first-class LocalSend peer, and it skips a self-signed certificate, a TLS
// server context and the RAM both cost. The phone still discovers us, still
// shows our name, and still sends; it just does it in the clear on the LAN,
// which is what the web portal on port 80 already does.
//
// Why discovery replies go over UDP only: the spec's preferred reply to an
// announcement is an HTTP POST to the announcer's /register, but a phone with
// encryption on serves that over HTTPS, and being a TLS *client* would bring
// the cost straight back. The spec's fallback, a multicast message with
// `announce:false`, needs nothing, and the official apps accept it.
//
// This file is the half with no Arduino in it: JSON in and out, the HTTP
// request head, the chunked body decoder, the session bookkeeping and where a
// file lands on the card. host-tests/localsend exercises all of it. The sockets
// and the SD card are in LocalSendReceiver.cpp.

#include <cstddef>
#include <cstdint>

namespace localsend {

constexpr uint16_t kPort = 53317;
constexpr uint8_t kMulticastGroup[4] = {224, 0, 0, 167};

// The most files one offer can carry. A folder send of more is accepted
// partially, which the spec allows: the rest get no token and the sender skips
// them. Kept modest because the whole offer lives in RAM while it is pending.
constexpr int kMaxFiles = 32;
constexpr size_t kIdLen = 48;
constexpr size_t kNameLen = 96;
constexpr size_t kTokenLen = 17;  // 16 hex digits and the terminator
constexpr size_t kAliasLen = 48;
constexpr size_t kFingerprintLen = 65;

// --- discovery ---------------------------------------------------------------

// Our own description, as announcement, multicast reply, /register and /info
// all carry it. `announce` < 0 leaves the field out (the HTTP bodies), 0 and 1
// write false and true. Returns the length written, or 0 if it did not fit.
size_t buildInfoJson(char* out, size_t capacity, const char* alias, const char* fingerprint, int announce);

struct Peer {
  bool valid = false;
  bool announce = false;
  char alias[kAliasLen] = {};
  char fingerprint[kFingerprintLen] = {};
};

// A multicast datagram. Anything that is not a JSON object with a fingerprint
// comes back !valid.
Peer parseAnnouncement(const char* data, size_t length);

// Whether a datagram calls for our multicast reply: a valid announcement that
// asked for answers and is not our own echo coming back off the group.
bool shouldReply(const Peer& peer, const char* ownFingerprint);

// --- HTTP --------------------------------------------------------------------

enum class Method : uint8_t { Other, Get, Post };

struct Request {
  Method method = Method::Other;
  char path[64] = {};
  char query[256] = {};
  bool hasLength = false;
  uint32_t contentLength = 0;
  bool chunked = false;
  bool expectContinue = false;
};

enum class HeadResult : uint8_t { NeedMore, Done, Bad };

// Parses a request head out of the first `length` bytes of `buffer`. Done sets
// `headLength` to where the body starts. NeedMore means no blank line yet;
// Bad means a malformed request line or a head that will never fit (the caller
// treats a full buffer that is still NeedMore as Bad).
HeadResult parseHead(const char* buffer, size_t length, Request& request, size_t& headLength);

enum class Route : uint8_t { Unknown, Info, Register, PrepareUpload, Upload, Cancel };
Route routeFor(const Request& request);

// Looks `key` up in a query string ("a=1&b=2"), percent-decoding the value.
// False when absent or when the decoded value does not fit.
bool queryParam(const char* query, const char* key, char* out, size_t capacity);

// Transfer-Encoding: chunked, decoded in place. Every call compacts the payload
// bytes of `data` to its front and returns how many there are, keeping its
// state across calls so a chunk header split between two reads still parses.
class ChunkedDecoder {
 public:
  size_t decode(uint8_t* data, size_t length);
  bool done() const { return state_ == State::Done; }
  bool failed() const { return state_ == State::Failed; }

 private:
  enum class State : uint8_t { Size, SizeExt, SizeLf, Data, DataCr, DataLf, Trailer, TrailerLf, Done, Failed };
  State state_ = State::Size;
  uint32_t remaining_ = 0;
  uint8_t sizeDigits_ = 0;
  bool trailerLineEmpty_ = true;
};

// --- the offer ----------------------------------------------------------------

struct IncomingFile {
  char id[kIdLen] = {};
  char name[kNameLen] = {};  // already reduced to a safe base name
  uint64_t size = 0;
  char token[kTokenLen] = {};
  bool done = false;
};

struct Offer {
  char senderAlias[kAliasLen] = {};
  int count = 0;     // files we hold, at most kMaxFiles
  int skipped = 0;   // files the sender offered beyond that
  uint64_t totalBytes = 0;
  IncomingFile files[kMaxFiles];
};

enum class OfferResult : uint8_t { Ok, BadJson, NoFiles };

// Reads a prepare-upload body. The preview field (which carries the whole text
// of a text message) is filtered out before it is ever stored.
OfferResult parseOffer(const char* body, size_t length, Offer& offer);

// The 200 body for an accepted offer: the session id and a token per file.
size_t buildOfferResponse(char* out, size_t capacity, const char* sessionId, const Offer& offer);

// An upload's query, checked against the session it names. Returns the HTTP
// status to answer with when it is refused, or 0 with `index` set to the file.
int checkUpload(const Offer& offer, const char* sessionId, const char* query, int& index);

// --- where it lands -----------------------------------------------------------

// Reduces a sender's file name to something FAT takes and that cannot climb out
// of its folder: the last path component, with control characters and
// \ / : * ? " < > | replaced, and leading dots dropped. Never empty.
void sanitizeName(const char* in, char* out, size_t capacity);

// Game Boy ROMs go where the Game Boy app looks; everything else, books first,
// goes to the card's root where the library finds it.
const char* folderFor(const char* name);

// "<folder>/<name>", or with n > 0 "<folder>/<stem> (n)<ext>" for the n-th
// name tried after a clash.
void destinationPath(const char* name, int n, char* out, size_t capacity);

// "12.3 MB" style, for the progress line.
void formatBytes(uint64_t bytes, char* out, size_t capacity);

}  // namespace localsend
