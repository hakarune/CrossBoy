#pragma once
// FORK CHANGE (CrossRetro): the simulator library has NetworkClient and
// NetworkUdp but no NetworkServer, and LocalSend's receiver
// (src/apps_local/localsend) holds one. This stand-in listens nowhere and never
// accepts, so the simulator builds and its File Transfer screen simply receives
// nothing. The device build uses the ESP32 core's real class.
#include <cstdint>

#include "NetworkClient.h"

class NetworkServer {
 public:
  NetworkServer() = default;
  void begin(uint16_t port = 0) { (void)port; }
  void setNoDelay(bool) {}
  void end() {}
  void stop() {}
  NetworkClient accept() { return NetworkClient(); }
  NetworkClient available() { return NetworkClient(); }
  explicit operator bool() const { return false; }
};
