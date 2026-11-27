// Arduino String for the Mac: a thin wrapper over std::string with the
// Arduino method names (think NSString methods on top of Swift's String).
#pragma once
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper*>(s))
#define FPSTR(s) (reinterpret_cast<const __FlashStringHelper*>(s))

class String {
 public:
  String() = default;
  String(const char* s) : s_(s ? s : "") {}
  String(const char* s, size_t n) : s_(s ? std::string(s, n) : std::string()) {}
  String(const std::string& s) : s_(s) {}
  String(const __FlashStringHelper* s) : s_(s ? reinterpret_cast<const char*>(s) : "") {}
  explicit String(char c) : s_(1, c) {}
  String(unsigned char v, unsigned char base = 10) { fromULL(v, base); }
  String(int v, unsigned char base = 10) { fromLL(v, base); }
  String(unsigned int v, unsigned char base = 10) { fromULL(v, base); }
  String(long v, unsigned char base = 10) { fromLL(v, base); }
  String(unsigned long v, unsigned char base = 10) { fromULL(v, base); }
  String(long long v, unsigned char base = 10) { fromLL(v, base); }
  String(unsigned long long v, unsigned char base = 10) { fromULL(v, base); }
  String(float v, unsigned int decimals = 2) { fromD(v, decimals); }
  String(double v, unsigned int decimals = 2) { fromD(v, decimals); }

  const char* c_str() const { return s_.c_str(); }
  unsigned int length() const { return (unsigned int)s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  bool reserve(unsigned int n) { s_.reserve(n); return true; }
  const std::string& std() const { return s_; }
  operator std::string() const { return s_; }

  char charAt(unsigned int i) const { return i < s_.size() ? s_[i] : 0; }
  void setCharAt(unsigned int i, char c) { if (i < s_.size()) s_[i] = c; }
  char operator[](unsigned int i) const { return charAt(i); }
  char& operator[](unsigned int i) { return s_[i]; }

  String& operator=(const char* s) { s_ = s ? s : ""; return *this; }
  String& operator=(const std::string& s) { s_ = s; return *this; }

  bool concat(const String& o) { s_ += o.s_; return true; }
  bool concat(const char* s) { if (s) s_ += s; return true; }
  bool concat(const char* s, unsigned int n) { if (s) s_.append(s, n); return true; }
  bool concat(char c) { s_ += c; return true; }
  template <typename T> bool concat(T v) { s_ += String(v).s_; return true; }
  String& operator+=(const String& o) { s_ += o.s_; return *this; }
  String& operator+=(const char* s) { if (s) s_ += s; return *this; }
  String& operator+=(char c) { s_ += c; return *this; }
  template <typename T> String& operator+=(T v) { s_ += String(v).s_; return *this; }

  int compareTo(const String& o) const { return s_.compare(o.s_); }
  bool equals(const String& o) const { return s_ == o.s_; }
  bool equals(const char* s) const { return s_ == (s ? s : ""); }
  bool equalsIgnoreCase(const String& o) const {
    if (o.s_.size() != s_.size()) return false;
    for (size_t i = 0; i < s_.size(); ++i)
      if (std::tolower((unsigned char)s_[i]) != std::tolower((unsigned char)o.s_[i])) return false;
    return true;
  }
  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator==(const char* s) const { return equals(s); }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  bool operator!=(const char* s) const { return !equals(s); }
  bool operator<(const String& o) const { return s_ < o.s_; }
  bool operator>(const String& o) const { return s_ > o.s_; }
  bool startsWith(const String& p, unsigned int off = 0) const { return s_.compare(off, p.s_.size(), p.s_) == 0 && off + p.s_.size() <= s_.size(); }
  bool endsWith(const String& p) const { return p.s_.size() <= s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0; }

  int indexOf(char c, unsigned int from = 0) const { auto i = s_.find(c, from); return i == std::string::npos ? -1 : (int)i; }
  int indexOf(const String& t, unsigned int from = 0) const { auto i = s_.find(t.s_, from); return i == std::string::npos ? -1 : (int)i; }
  int lastIndexOf(char c) const { auto i = s_.rfind(c); return i == std::string::npos ? -1 : (int)i; }
  int lastIndexOf(char c, unsigned int from) const { auto i = s_.rfind(c, from); return i == std::string::npos ? -1 : (int)i; }
  int lastIndexOf(const String& t) const { auto i = s_.rfind(t.s_); return i == std::string::npos ? -1 : (int)i; }
  String substring(unsigned int from) const { return from >= s_.size() ? String() : String(s_.substr(from)); }
  String substring(unsigned int from, unsigned int to) const {
    if (from > to) { unsigned int t = from; from = to; to = t; }
    if (from >= s_.size()) return String();
    if (to > s_.size()) to = (unsigned int)s_.size();
    return String(s_.substr(from, to - from));
  }
  void replace(char a, char b) { for (auto& c : s_) if (c == a) c = b; }
  void replace(const String& a, const String& b) {
    if (a.s_.empty()) return;
    size_t p = 0;
    while ((p = s_.find(a.s_, p)) != std::string::npos) { s_.replace(p, a.s_.size(), b.s_); p += b.s_.size(); }
  }
  void remove(unsigned int i) { if (i < s_.size()) s_.erase(i); }
  void remove(unsigned int i, unsigned int n) { if (i < s_.size()) s_.erase(i, n); }
  void toLowerCase() { for (auto& c : s_) c = (char)std::tolower((unsigned char)c); }
  void toUpperCase() { for (auto& c : s_) c = (char)std::toupper((unsigned char)c); }
  void trim() {
    size_t a = 0, b = s_.size();
    while (a < b && std::isspace((unsigned char)s_[a])) ++a;
    while (b > a && std::isspace((unsigned char)s_[b - 1])) --b;
    s_ = s_.substr(a, b - a);
  }
  long toInt() const { return std::strtol(s_.c_str(), nullptr, 10); }
  float toFloat() const { return std::strtof(s_.c_str(), nullptr); }
  double toDouble() const { return std::strtod(s_.c_str(), nullptr); }
  void getBytes(unsigned char* buf, unsigned int n, unsigned int idx = 0) const {
    if (!n) return;
    size_t k = idx < s_.size() ? std::min<size_t>(n - 1, s_.size() - idx) : 0;
    if (k) std::memcpy(buf, s_.data() + idx, k);
    buf[k] = 0;
  }
  void toCharArray(char* buf, unsigned int n, unsigned int idx = 0) const { getBytes((unsigned char*)buf, n, idx); }
  const char* begin() const { return s_.c_str(); }
  const char* end() const { return s_.c_str() + s_.size(); }

  friend String operator+(const String& a, const String& b) { return String(a.s_ + b.s_); }
  friend String operator+(const String& a, const char* b) { return String(a.s_ + (b ? b : "")); }
  friend String operator+(const char* a, const String& b) { return String(std::string(a ? a : "") + b.s_); }
  friend String operator+(const String& a, char b) { return String(a.s_ + b); }
  friend String operator+(char a, const String& b) { return String(std::string(1, a) + b.s_); }
  template <typename T> friend String operator+(const String& a, T b) { return a + String(b); }

 private:
  void fromLL(long long v, unsigned base) {
    if (base == 10) { s_ = std::to_string(v); return; }
    if (v < 0) { fromULL((unsigned long long)(-v), base); s_ = "-" + s_; } else fromULL(v, base);
  }
  void fromULL(unsigned long long v, unsigned base) {
    if (base < 2 || base > 36) base = 10;
    char buf[72]; int i = 71; buf[i] = 0;
    do { int d = (int)(v % base); buf[--i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= base; } while (v);
    s_ = buf + i;
  }
  void fromD(double v, unsigned dec) { char b[64]; std::snprintf(b, sizeof b, "%.*f", (int)dec, v); s_ = b; }
  std::string s_;
};
