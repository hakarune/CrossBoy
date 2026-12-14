#pragma once

#include <string>

// SEND A LINK. While the receive screen is open the reader advertises one
// Bluetooth service, and the CrossRetro "send a link" web page (hosted on the
// project's GitHub Pages, opened on a phone or computer) writes a web address
// into it with Web Bluetooth. Nothing leaves the room: no server, no account,
// and the radio is on only while that screen is.
//
// The page writes the address in pieces of at most 20 bytes, each appended,
// and ends it with a newline. The newline is what makes a link: a half-sent
// one is never handed over.
//
// Only one Bluetooth user at a time: the page turner's radio is off outside a
// book, and start() refuses when the stack is already up.
namespace blelink {

// The service and characteristic the page looks for. Random, fixed forever:
// pages/link/index.html carries the same two.
inline constexpr const char* kServiceUuid = "7a1f0001-3c4b-4e7a-9d5e-c205b0751e00";
inline constexpr const char* kLinkUuid = "7a1f0002-3c4b-4e7a-9d5e-c205b0751e00";
// The name the phone's chooser shows.
inline constexpr const char* kDeviceName = "CrossRetro";
inline constexpr size_t kMaxLinkBytes = 1024;

// False when this build has no Bluetooth or the stack would not start.
bool start();
void stop();
bool running();
// A whole link, once one has arrived; then empty again until the next.
bool take(std::string& link);

// The part that is tested on the host: bytes in, links out.
class Assembler {
 public:
  // Appends one write. Returns true when it completed a link.
  bool feed(const char* data, size_t len);
  // The last completed link (trimmed, http(s) only, else empty).
  const std::string& link() const { return link_; }

 private:
  std::string partial_;
  std::string link_;
  bool overflow_ = false;
};

}  // namespace blelink
