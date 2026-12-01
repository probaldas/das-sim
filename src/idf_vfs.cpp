// ESP-IDF's virtual file system for DasSim. On the watch, firmware mounts a
// FAT partition at a path like /spiflash and then uses plain fopen()/mkdir().
// Here a mount maps that path to <data dir>/<path>, and DasSim's own fopen,
// mkdir, stat, access, rename, unlink, remove and opendir rewrite paths under
// a mount point before calling the Mac's. Paths outside a mount are untouched.
// (Defining these in the program makes its own calls bind here; the real ones
// are found with dlsym(RTLD_NEXT).)
#include <dirent.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "DasSim.h"
#include "esp_vfs_fat.h"

namespace {
std::mutex g_lock;
std::vector<std::string>& mounts() { static std::vector<std::string> m; return m; }

// The mapped path, or nullptr when the path isn't under a mount point.
bool mapPath(const char* path, std::string& out) {
  if (!path || path[0] != '/') return false;
  std::lock_guard<std::mutex> l(g_lock);
  for (auto& m : mounts()) {
    size_t n = m.size();
    if (std::strncmp(path, m.c_str(), n) == 0 && (path[n] == 0 || path[n] == '/')) {
      out = dassim::dataDir() + "/fs" + path;
      return true;
    }
  }
  return false;
}
template <class F> F real(const char* name) { return reinterpret_cast<F>(dlsym(RTLD_NEXT, name)); }
#define MAPPED(p) std::string m_; const char* p##_ = mapPath(p, m_) ? m_.c_str() : p

void mkdirs(const std::string& dir) {
  static auto rmk = real<int (*)(const char*, mode_t)>("mkdir");
  for (size_t i = 1; i <= dir.size(); i++)
    if (i == dir.size() || dir[i] == '/') rmk(dir.substr(0, i).c_str(), 0755);
}
}  // namespace

extern "C" void dassim_vfs_mount(const char* base) {
  if (!base || base[0] != '/') return;
  { std::lock_guard<std::mutex> l(g_lock); mounts().push_back(base); }
  mkdirs(dassim::dataDir() + "/fs" + base);
}
extern "C" esp_err_t esp_vfs_fat_spiflash_mount_rw_wl(const char* base, const char*, const esp_vfs_fat_mount_config_t*,
                                                      wl_handle_t* wl) {
  dassim_vfs_mount(base);
  if (wl) *wl = 0;
  return ESP_OK;
}
extern "C" esp_err_t esp_vfs_fat_spiflash_unmount_rw_wl(const char*, wl_handle_t) { return ESP_OK; }
extern "C" esp_err_t esp_vfs_fat_spiflash_mount_ro(const char* base, const char*, const esp_vfs_fat_mount_config_t*) {
  dassim_vfs_mount(base);
  return ESP_OK;
}

extern "C" FILE* fopen(const char* path, const char* mode) {
  static auto f = real<FILE* (*)(const char*, const char*)>("fopen");
  MAPPED(path);
  return f(path_, mode);
}
extern "C" int mkdir(const char* path, mode_t mode) {
  static auto f = real<int (*)(const char*, mode_t)>("mkdir");
  MAPPED(path);
  return f(path_, mode);
}
extern "C" int stat(const char* path, struct stat* st) {
  static auto f = real<int (*)(const char*, struct stat*)>("stat");
  MAPPED(path);
  return f(path_, st);
}
extern "C" int access(const char* path, int mode) {
  static auto f = real<int (*)(const char*, int)>("access");
  MAPPED(path);
  return f(path_, mode);
}
extern "C" int unlink(const char* path) {
  static auto f = real<int (*)(const char*)>("unlink");
  MAPPED(path);
  return f(path_);
}
extern "C" int remove(const char* path) {
  static auto f = real<int (*)(const char*)>("remove");
  MAPPED(path);
  return f(path_);
}
extern "C" int rename(const char* from, const char* to) {
  static auto f = real<int (*)(const char*, const char*)>("rename");
  std::string a, b;
  const char* from_ = mapPath(from, a) ? a.c_str() : from;
  const char* to_ = mapPath(to, b) ? b.c_str() : to;
  return f(from_, to_);
}
extern "C" DIR* opendir(const char* path) {
  static auto f = real<DIR* (*)(const char*)>("opendir");
  MAPPED(path);
  return f(path_);
}
