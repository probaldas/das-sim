// ESP-IDF NVS for DasSim, stored exactly like Arduino Preferences (same
// files, <data dir>/nvs/<namespace>.nvs), so the two APIs see each other's
// keys like they do on the watch. Each call opens the namespace fresh, so
// several handles on one namespace always agree.
#include <Arduino.h>
#include <Preferences.h>
#include <dirent.h>
#include <map>
#include <mutex>
#include <string>
#include <unistd.h>

#include "DasSim.h"
#include "nvs_flash.h"

namespace {
struct Handle { std::string ns; bool readOnly; };
std::mutex g_lock;
std::map<nvs_handle_t, Handle> g_handles;
nvs_handle_t g_next = 1;
bool g_init = false;

const Handle* find(nvs_handle_t h) {
  auto it = g_handles.find(h);
  return it == g_handles.end() ? nullptr : &it->second;
}
// Run fn with the handle's namespace open (read-only unless writing).
template <class F>
esp_err_t with(nvs_handle_t h, bool write, F fn) {
  std::lock_guard<std::mutex> l(g_lock);
  const Handle* hd = find(h);
  if (!hd) return ESP_ERR_NVS_INVALID_HANDLE;
  if (write && hd->readOnly) return ESP_ERR_NVS_READ_ONLY;
  Preferences p;
  if (!p.begin(hd->ns.c_str(), !write)) return ESP_FAIL;
  esp_err_t r = fn(p);
  p.end();
  return r;
}
}  // namespace

extern "C" esp_err_t nvs_flash_init(void) { g_init = true; return ESP_OK; }
extern "C" esp_err_t nvs_flash_deinit(void) { g_init = false; return ESP_OK; }
extern "C" esp_err_t nvs_flash_erase(void) {
  std::lock_guard<std::mutex> l(g_lock);
  std::string dir = dassim::dataDir() + "/nvs";
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n.size() > 4 && n.compare(n.size() - 4, 4, ".nvs") == 0) unlink((dir + "/" + n).c_str());
    }
    closedir(d);
  }
  return ESP_OK;
}

extern "C" esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* out) {
  if (!ns || !out || std::strlen(ns) > 15) return ESP_ERR_NVS_INVALID_NAME;
  std::lock_guard<std::mutex> l(g_lock);
  if (mode == NVS_READONLY) {
    // On the watch a read-only open of a namespace that was never written fails.
    if (access((dassim::dataDir() + "/nvs/" + ns + ".nvs").c_str(), F_OK) != 0) return ESP_ERR_NVS_NOT_FOUND;
  }
  *out = g_next++;
  g_handles[*out] = Handle{ns, mode == NVS_READONLY};
  return ESP_OK;
}
extern "C" esp_err_t nvs_open_from_partition(const char*, const char* ns, nvs_open_mode_t mode, nvs_handle_t* out) {
  return nvs_open(ns, mode, out);
}
extern "C" void nvs_close(nvs_handle_t h) { std::lock_guard<std::mutex> l(g_lock); g_handles.erase(h); }
extern "C" esp_err_t nvs_commit(nvs_handle_t h) {
  std::lock_guard<std::mutex> l(g_lock);
  return find(h) ? ESP_OK : ESP_ERR_NVS_INVALID_HANDLE;  // every write is saved at once
}
extern "C" esp_err_t nvs_erase_key(nvs_handle_t h, const char* key) {
  return with(h, true, [&](Preferences& p) { return p.isKey(key) && p.remove(key) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND; });
}
extern "C" esp_err_t nvs_erase_all(nvs_handle_t h) {
  return with(h, true, [&](Preferences& p) { return p.clear() ? ESP_OK : ESP_FAIL; });
}

#define DASSIM_NVS_INT(suffix, type, put, get)                                                      \
  extern "C" esp_err_t nvs_set_##suffix(nvs_handle_t h, const char* key, type value) {              \
    return with(h, true, [&](Preferences& p) { return p.put(key, value) ? ESP_OK : ESP_FAIL; });     \
  }                                                                                                 \
  extern "C" esp_err_t nvs_get_##suffix(nvs_handle_t h, const char* key, type* out) {               \
    return with(h, false, [&](Preferences& p) {                                                     \
      if (!p.isKey(key)) return ESP_ERR_NVS_NOT_FOUND;                                              \
      *out = (type)p.get(key);                                                                      \
      return ESP_OK;                                                                                \
    });                                                                                             \
  }
DASSIM_NVS_INT(i8, int8_t, putChar, getChar)
DASSIM_NVS_INT(u8, uint8_t, putUChar, getUChar)
DASSIM_NVS_INT(i16, int16_t, putShort, getShort)
DASSIM_NVS_INT(u16, uint16_t, putUShort, getUShort)
DASSIM_NVS_INT(i32, int32_t, putInt, getInt)
DASSIM_NVS_INT(u32, uint32_t, putUInt, getUInt)
DASSIM_NVS_INT(i64, int64_t, putLong64, getLong64)
DASSIM_NVS_INT(u64, uint64_t, putULong64, getULong64)
#undef DASSIM_NVS_INT

extern "C" esp_err_t nvs_set_str(nvs_handle_t h, const char* key, const char* value) {
  return with(h, true, [&](Preferences& p) { p.putString(key, value); return ESP_OK; });
}
// Like the real call: out == NULL asks for the length (including the NUL).
extern "C" esp_err_t nvs_get_str(nvs_handle_t h, const char* key, char* out, size_t* length) {
  return with(h, false, [&](Preferences& p) {
    if (!p.isKey(key) || p.getType(key) != PT_STR) return ESP_ERR_NVS_NOT_FOUND;
    String s = p.getString(key);
    size_t need = s.length() + 1;
    if (!out) { *length = need; return ESP_OK; }
    if (*length < need) return ESP_ERR_NVS_INVALID_LENGTH;
    std::memcpy(out, s.c_str(), need);
    *length = need;
    return ESP_OK;
  });
}
extern "C" esp_err_t nvs_set_blob(nvs_handle_t h, const char* key, const void* value, size_t length) {
  return with(h, true, [&](Preferences& p) { p.putBytes(key, value, length); return ESP_OK; });
}
extern "C" esp_err_t nvs_get_blob(nvs_handle_t h, const char* key, void* out, size_t* length) {
  return with(h, false, [&](Preferences& p) {
    if (!p.isKey(key) || p.getType(key) != PT_BLOB) return ESP_ERR_NVS_NOT_FOUND;
    size_t need = p.getBytesLength(key);
    if (!out) { *length = need; return ESP_OK; }
    if (*length < need) return ESP_ERR_NVS_INVALID_LENGTH;
    p.getBytes(key, out, need);
    *length = need;
    return ESP_OK;
  });
}
