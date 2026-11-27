// Preferences file format: one entry per line, human readable on purpose
// (`cat` the file to see what the firmware saved):
//   <type> <key> <value>
// numbers in decimal; strings and blobs in hex so any byte survives.
#include <Preferences.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <sys/stat.h>

#include "DasSim.h"

namespace {
std::recursive_mutex g_lock;  // same file may be opened from two tasks
const char* kTypeNames[] = {"i8", "u8", "i16", "u16", "i32", "u32", "i64", "u64", "str", "blob"};
std::string toHex(const std::vector<uint8_t>& b) {
  static const char* d = "0123456789abcdef";
  std::string s;
  for (uint8_t c : b) { s += d[c >> 4]; s += d[c & 15]; }
  return s.empty() ? "-" : s;
}
std::vector<uint8_t> fromHex(const std::string& s) {
  std::vector<uint8_t> b;
  if (s == "-") return b;
  for (size_t i = 0; i + 1 < s.size(); i += 2) b.push_back((uint8_t)std::stoi(s.substr(i, 2), nullptr, 16));
  return b;
}
}  // namespace

bool Preferences::begin(const char* name, bool readOnly, const char*) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (open_ || !name || !*name || std::strlen(name) > 15) return false;  // NVS limit: 15 chars
  std::string dir = dassim::dataDir() + "/nvs";
  mkdir(dir.c_str(), 0755);
  path_ = dir + "/" + name + ".nvs";
  readOnly_ = readOnly;
  entries_.clear();
  std::ifstream in(path_);
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string type, key, value;
    if (!(ls >> type >> key >> value)) continue;
    for (int t = 0; t < PT_INVALID; ++t) {
      if (type != kTypeNames[t]) continue;
      Entry e; e.type = (PreferenceType)t;
      if (t <= PT_U64) e.num = std::stoll(value); else e.bytes = fromHex(value);
      entries_[key] = e;
    }
  }
  open_ = true;
  return true;
}

void Preferences::end() { open_ = false; entries_.clear(); }

bool Preferences::save() {
  std::ofstream out(path_ + ".tmp", std::ios::trunc);
  for (auto& kv : entries_) {
    out << kTypeNames[kv.second.type] << ' ' << kv.first << ' ';
    if (kv.second.type <= PT_U64) out << kv.second.num; else out << toHex(kv.second.bytes);
    out << '\n';
  }
  out.close();
  return std::rename((path_ + ".tmp").c_str(), path_.c_str()) == 0;  // atomic, like NVS commits
}

bool Preferences::clear() {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!open_ || readOnly_) return false;
  entries_.clear();
  return save();
}
bool Preferences::remove(const char* key) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!open_ || readOnly_ || !entries_.erase(key)) return false;
  return save();
}
bool Preferences::isKey(const char* key) { return open_ && key && entries_.count(key); }
PreferenceType Preferences::getType(const char* key) {
  auto it = open_ && key ? entries_.find(key) : entries_.end();
  return it == entries_.end() ? PT_INVALID : it->second.type;
}

size_t Preferences::putNum(const char* k, PreferenceType t, int64_t v, size_t n) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!open_ || readOnly_ || !k || std::strlen(k) > 15) return 0;
  Entry e; e.type = t; e.num = v;
  entries_[k] = e;
  return save() ? n : 0;
}
size_t Preferences::putBytesTyped(const char* k, PreferenceType t, const void* v, size_t n) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!open_ || readOnly_ || !k || std::strlen(k) > 15) return 0;
  Entry e; e.type = t;
  e.bytes.assign((const uint8_t*)v, (const uint8_t*)v + n);
  entries_[k] = e;
  return save() ? (n ? n : 1) : 0;
}
int64_t Preferences::getNum(const char* k, int64_t d) {
  auto it = open_ && k ? entries_.find(k) : entries_.end();
  return (it == entries_.end() || it->second.type > PT_U64) ? d : it->second.num;
}
size_t Preferences::getString(const char* k, char* buf, size_t max) {
  auto it = open_ && k ? entries_.find(k) : entries_.end();
  if (it == entries_.end() || it->second.type != PT_STR) return 0;
  size_t n = it->second.bytes.size();
  if (!buf) return n + 1;
  if (n + 1 > max) return 0;
  std::memcpy(buf, it->second.bytes.data(), n);
  buf[n] = 0;
  return n + 1;
}
String Preferences::getString(const char* k, String d) {
  auto it = open_ && k ? entries_.find(k) : entries_.end();
  if (it == entries_.end() || it->second.type != PT_STR) return d;
  return String((const char*)it->second.bytes.data(), it->second.bytes.size());
}
size_t Preferences::getBytesLength(const char* k) {
  auto it = open_ && k ? entries_.find(k) : entries_.end();
  return (it == entries_.end() || it->second.type != PT_BLOB) ? 0 : it->second.bytes.size();
}
size_t Preferences::getBytes(const char* k, void* buf, size_t max) {
  auto it = open_ && k ? entries_.find(k) : entries_.end();
  if (it == entries_.end() || it->second.type != PT_BLOB) return 0;
  size_t n = it->second.bytes.size();
  if (!buf) return n;
  if (n > max) return 0;
  std::memcpy(buf, it->second.bytes.data(), n);
  return n;
}
