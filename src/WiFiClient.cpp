#include <WiFiClient.h>

#include <fcntl.h>
#include <netdb.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>

#include "DasSim.h"

int WiFiClient::connect(const char* host, uint16_t port) {
  stop();
  if (!dassim::state().wifiConnected) return 0;
  addrinfo hints{}, *res = nullptr;
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, std::to_string(port).c_str(), &hints, &res) != 0) return 0;
  for (addrinfo* a = res; a; a = a->ai_next) {
    int fd = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (fd < 0) continue;
    if (::connect(fd, a->ai_addr, a->ai_addrlen) == 0) { fd_ = fd; break; }
    ::close(fd);
  }
  freeaddrinfo(res);
  if (fd_ >= 0) { int one = 1; setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one); }
  return fd_ >= 0;
}
size_t WiFiClient::write(const uint8_t* buf, size_t n) {
  if (fd_ < 0) return 0;
  size_t sent = 0;
  while (sent < n) {
    ssize_t k = ::send(fd_, buf + sent, n - sent, 0);
    if (k < 0) { if (errno == EINTR) continue; if (errno == EAGAIN) { usleep(1000); continue; } stop(); break; }
    sent += (size_t)k;
  }
  return sent;
}
int WiFiClient::available() {
  if (fd_ < 0) return 0;
  int n = 0;
  if (ioctl(fd_, FIONREAD, &n) < 0) return 0;
  return n + (peeked_ >= 0 ? 1 : 0);
}
int WiFiClient::read() {
  if (peeked_ >= 0) { int c = peeked_; peeked_ = -1; return c; }
  uint8_t c;
  return read(&c, 1) == 1 ? c : -1;
}
int WiFiClient::read(uint8_t* buf, size_t n) {
  if (fd_ < 0 || n == 0) return -1;
  size_t off = 0;
  if (peeked_ >= 0) { buf[off++] = (uint8_t)peeked_; peeked_ = -1; if (off == n) return 1; }
  if (available() == 0) return off ? (int)off : -1;
  ssize_t k = ::recv(fd_, buf + off, n - off, 0);
  if (k <= 0) return off ? (int)off : -1;
  return (int)(off + k);
}
int WiFiClient::peek() {
  if (peeked_ < 0 && available() > 0) { uint8_t c; if (::recv(fd_, &c, 1, 0) == 1) peeked_ = c; }
  return peeked_;
}
void WiFiClient::stop() {
  if (shared_) { shared_.reset(); fd_ = -1; return; }  // last copy closes (see WebServer)
  if (fd_ >= 0) ::close(fd_);
  fd_ = -1;
  peeked_ = -1;
}
uint8_t WiFiClient::connected() {
  if (fd_ < 0) return 0;
  if (peeked_ >= 0) return 1;
  char c;
  ssize_t k = ::recv(fd_, &c, 1, MSG_PEEK | MSG_DONTWAIT);
  if (k == 0) return 0;  // peer closed
  if (k < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return 0;
  return 1;
}
