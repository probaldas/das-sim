#pragma once
#include <cstdint>
#include <cstdio>
#include "Print.h"
#include "WString.h"

class IPAddress {
 public:
  IPAddress() = default;
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) : b_{a, b, c, d} {}
  IPAddress(uint32_t v) { std::memcpy(b_, &v, 4); }  // network byte order, like the ESP32 core
  operator uint32_t() const { uint32_t v; std::memcpy(&v, b_, 4); return v; }
  uint8_t operator[](int i) const { return b_[i & 3]; }
  uint8_t& operator[](int i) { return b_[i & 3]; }
  bool operator==(const IPAddress& o) const { return std::memcmp(b_, o.b_, 4) == 0; }
  bool operator!=(const IPAddress& o) const { return !(*this == o); }
  bool fromString(const char* s) {
    unsigned a, b, c, d;
    if (!s || std::sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false;
    b_[0] = a; b_[1] = b; b_[2] = c; b_[3] = d;
    return true;
  }
  bool fromString(const String& s) { return fromString(s.c_str()); }
  String toString() const { char s[16]; std::snprintf(s, sizeof s, "%u.%u.%u.%u", b_[0], b_[1], b_[2], b_[3]); return String(s); }
  size_t printTo(Print& p) const { return p.print(toString()); }

 private:
  uint8_t b_[4] = {0, 0, 0, 0};
};
static const IPAddress INADDR_NONE(0, 0, 0, 0);
