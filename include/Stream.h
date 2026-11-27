#pragma once
#include <cctype>
#include "Print.h"

uint32_t millis();

class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  void setTimeout(unsigned long ms) { timeout_ = ms; }
  unsigned long getTimeout() const { return timeout_; }

  size_t readBytes(uint8_t* buf, size_t n) {
    size_t k = 0;
    while (k < n) { int c = timedRead(); if (c < 0) break; buf[k++] = (uint8_t)c; }
    return k;
  }
  size_t readBytes(char* buf, size_t n) { return readBytes((uint8_t*)buf, n); }
  String readString() { String s; int c; while ((c = timedRead()) >= 0) s += (char)c; return s; }
  String readStringUntil(char t) { String s; int c; while ((c = timedRead()) >= 0 && c != t) s += (char)c; return s; }
  long parseInt() {
    int c;
    do { c = timedPeek(); if (c < 0) return 0; if (c == '-' || std::isdigit(c)) break; read(); } while (true);
    bool neg = false; long v = 0;
    if (c == '-') { neg = true; read(); }
    while ((c = timedPeek()) >= 0 && std::isdigit(c)) { v = v * 10 + (c - '0'); read(); }
    return neg ? -v : v;
  }

 protected:
  int timedRead() { uint32_t t = millis(); do { int c = read(); if (c >= 0) return c; } while (millis() - t < timeout_); return -1; }
  int timedPeek() { uint32_t t = millis(); do { int c = peek(); if (c >= 0) return c; } while (millis() - t < timeout_); return -1; }
  unsigned long timeout_ = 1000;
};
