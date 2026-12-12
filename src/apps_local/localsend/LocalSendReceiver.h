#pragma once

// The LocalSend receiver: multicast discovery on 224.0.0.167:53317 and a small
// HTTP server on TCP 53317 that takes prepare-upload, upload and cancel.
//
// Runs beside the web portal for as long as the File Transfer screen is up, so
// there is no extra mode to pick: open File Transfer, and both the browser and
// the LocalSend app can reach the device. The protocol logic is in
// LocalSendCore (host-tested); this file is sockets and the SD card.
//
// One connection at a time, on purpose. The sender's uploads arrive one after
// another, and every response closes its connection, so a second socket would
// only ever hold a request waiting for the first. A pending prepare-upload is
// the one connection kept open across loop passes: it is answered when the
// person on the device chooses Accept or Decline.

#include <NetworkClient.h>
#include <NetworkServer.h>
#include <NetworkUdp.h>

#include <memory>
#include <string>

#include "LocalSendCore.h"

class HalFile;

namespace localsend {

class Receiver {
 public:
  enum class Phase : uint8_t { Off, Listening, Asking, Receiving, Finished, Failed };

  Receiver();
  ~Receiver();
  Receiver(const Receiver&) = delete;
  Receiver& operator=(const Receiver&) = delete;

  // Wi-Fi must already be up (STA or AP). False if a socket could not open.
  bool begin();
  void end();
  // Non-blocking apart from a bounded burst of upload bytes. Call every loop.
  void poll();

  void accept();
  void decline();
  // Clears a Finished or Failed screen back to Listening.
  void dismiss();

  Phase phase() const { return phase_; }
  const Offer& offer() const { return *offer_; }
  const char* alias() const { return alias_.c_str(); }
  const char* message() const { return message_; }
  const char* currentName() const;
  uint64_t receivedBytes() const { return received_; }
  int filesDone() const { return filesDone_; }

  // True once per change worth a repaint; progress is throttled so the panel
  // is not refreshed for every packet.
  bool takeRepaint();

 private:
  enum class Conn : uint8_t { None, Head, Body, Holding, Upload };

  void pollUdp();
  void announce(bool asReply);
  void pollTcp();
  void readHead();
  void dispatch();
  void readBody();
  void finishBody();
  void readUpload();
  void startUpload();
  void endUpload(bool ok);
  void respond(int status, const char* json = nullptr);
  void closeConn();
  void fail(const char* why);
  void setPhase(Phase p);

  Phase phase_ = Phase::Off;
  NetworkUDP udp_;
  NetworkServer server_;
  NetworkClient conn_;
  Conn connState_ = Conn::None;
  Request request_;
  Route route_ = Route::Unknown;
  ChunkedDecoder chunks_;
  uint32_t bodyLeft_ = 0;
  unsigned long lastActivity_ = 0;
  unsigned long lastAnnounce_ = 0;
  int announcesSent_ = 0;

  std::string alias_;
  char fingerprint_[33] = {};
  char sessionId_[kTokenLen] = {};
  IPAddress senderIp_;
  std::unique_ptr<Offer> offer_;
  std::unique_ptr<HalFile> file_;
  char filePath_[160] = {};
  int fileIndex_ = -1;
  uint64_t fileWritten_ = 0;
  uint64_t received_ = 0;
  int filesDone_ = 0;
  const char* message_ = "";

  // The request head, then reused as the body (prepare-upload JSON) and as the
  // upload copy buffer. Heap, so the receiver costs nothing until begin().
  std::unique_ptr<char[]> buf_;
  size_t bufLen_ = 0;
  std::string body_;

  bool repaint_ = false;
  unsigned long lastProgressPaint_ = 0;
};

}  // namespace localsend
