// WiFiClient: a plain TCP socket (DasSim). Enough for simple clients; most
// firmware goes through HTTPClient, which DasSim runs on libcurl instead.
#pragma once
#include <cstdint>
#include "IPAddress.h"
#include "Stream.h"

class WiFiClient : public Stream {
 public:
  WiFiClient() = default;
  explicit WiFiClient(int fd) : fd_(fd) {}
  virtual ~WiFiClient() {}
  virtual int connect(const char* host, uint16_t port);
  virtual int connect(IPAddress ip, uint16_t port) { return connect(ip.toString().c_str(), port); }
  int connect(const char* host, uint16_t port, int32_t timeoutMs) { (void)timeoutMs; return connect(host, port); }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* buf, size_t n) override;
  using Print::write;
  int available() override;
  int read() override;
  int read(uint8_t* buf, size_t n);
  int peek() override;
  void flush() override {}
  virtual void stop();
  virtual uint8_t connected();
  operator bool() { return connected(); }
  void setNoDelay(bool) {}
  int fd() const { return fd_; }
  // Server side: the socket is shared between copies (like the ESP32 core).
  std::shared_ptr<int> shared_;

 protected:
  int fd_ = -1;
  int peeked_ = -1;
};
#include <memory>
