#include <FS.h>
#include <LittleFS.h>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <algorithm>

#include "DasSim.h"

namespace fs {

class FileImpl {
 public:
  FILE* f = nullptr;
  bool dir = false;
  std::string path;       // path as the firmware sees it ("/badges/1.json")
  std::string host;       // real path on the Mac
  std::string nameOnly;
  std::vector<std::string> entries;  // directory listing
  size_t next = 0;
  const FS* owner = nullptr;
  ~FileImpl() { if (f) std::fclose(f); }
};

static std::string baseName(const std::string& p) {
  auto i = p.find_last_of('/');
  return i == std::string::npos ? p : p.substr(i + 1);
}

std::string FS::root() const { return dassim::dataDir() + "/" + name_; }
std::string FS::hostPath(const char* path) const {
  std::string p = path ? path : "/";
  if (p.empty() || p[0] != '/') p = "/" + p;
  if (p.find("..") != std::string::npos) p = "/invalid";  // stay inside the folder
  return root() + p;
}

File FS::open(const char* path, const char* mode, bool create) {
  if (!mounted_ || !path) return File();
  auto impl = std::make_shared<FileImpl>();
  impl->owner = this;
  impl->path = path;
  impl->host = hostPath(path);
  impl->nameOnly = baseName(impl->path);
  struct stat st;
  bool exists = ::stat(impl->host.c_str(), &st) == 0;
  if (exists && S_ISDIR(st.st_mode)) {
    impl->dir = true;
    if (DIR* d = ::opendir(impl->host.c_str())) {
      while (dirent* e = ::readdir(d)) {
        if (e->d_name[0] == '.') continue;
        impl->entries.push_back(e->d_name);
      }
      ::closedir(d);
    }
    std::sort(impl->entries.begin(), impl->entries.end());
    return File(impl);
  }
  std::string m = mode ? mode : "r";
  if (m[0] == 'r' && !exists) return File();
  if (m[0] != 'r' || create) {
    // Like LittleFS with create=true, make missing parent folders.
    std::string parent = impl->host.substr(0, impl->host.find_last_of('/'));
    for (size_t i = root().size() + 1; i <= parent.size(); ++i)
      if (i == parent.size() || parent[i] == '/') ::mkdir(parent.substr(0, i).c_str(), 0755);
  }
  std::string cm = m + (m.find('b') == std::string::npos ? "b" : "");
  impl->f = std::fopen(impl->host.c_str(), cm.c_str());
  if (!impl->f) return File();
  return File(impl);
}
bool FS::exists(const char* path) { struct stat st; return mounted_ && ::stat(hostPath(path).c_str(), &st) == 0; }
bool FS::remove(const char* path) { return mounted_ && ::unlink(hostPath(path).c_str()) == 0; }
bool FS::rename(const char* a, const char* b) { return mounted_ && ::rename(hostPath(a).c_str(), hostPath(b).c_str()) == 0; }
bool FS::mkdir(const char* path) { return mounted_ && (::mkdir(hostPath(path).c_str(), 0755) == 0 || errno == EEXIST); }
bool FS::rmdir(const char* path) { return mounted_ && ::rmdir(hostPath(path).c_str()) == 0; }

size_t File::write(uint8_t c) { return (p_ && p_->f) ? std::fwrite(&c, 1, 1, p_->f) : 0; }
size_t File::write(const uint8_t* buf, size_t n) { return (p_ && p_->f) ? std::fwrite(buf, 1, n, p_->f) : 0; }
int File::available() { return (p_ && p_->f) ? (int)(size() - position()) : 0; }
int File::read() { if (!p_ || !p_->f) return -1; int c = std::fgetc(p_->f); return c == EOF ? -1 : c; }
int File::peek() { if (!p_ || !p_->f) return -1; int c = std::fgetc(p_->f); if (c != EOF) std::ungetc(c, p_->f); return c == EOF ? -1 : c; }
void File::flush() { if (p_ && p_->f) std::fflush(p_->f); }
size_t File::read(uint8_t* buf, size_t n) { return (p_ && p_->f) ? std::fread(buf, 1, n, p_->f) : 0; }
bool File::seek(uint32_t pos, SeekMode mode) {
  if (!p_ || !p_->f) return false;
  return std::fseek(p_->f, (long)pos, mode == SeekSet ? SEEK_SET : mode == SeekCur ? SEEK_CUR : SEEK_END) == 0;
}
size_t File::position() const { return (p_ && p_->f) ? (size_t)std::ftell(p_->f) : 0; }
size_t File::size() const {
  if (!p_ || !p_->f) return 0;
  std::fflush(p_->f);
  struct stat st;
  return ::fstat(fileno(p_->f), &st) == 0 ? (size_t)st.st_size : 0;
}
void File::close() { p_.reset(); }
File::operator bool() const { return p_ && (p_->f || p_->dir); }
time_t File::getLastWrite() { struct stat st; return (p_ && ::stat(p_->host.c_str(), &st) == 0) ? st.st_mtime : 0; }
const char* File::path() const { return p_ ? p_->path.c_str() : nullptr; }
const char* File::name() const { return p_ ? p_->nameOnly.c_str() : nullptr; }
bool File::isDirectory() const { return p_ && p_->dir; }
File File::openNextFile(const char* mode) {
  if (!p_ || !p_->dir || p_->next >= p_->entries.size()) return File();
  std::string child = p_->path + (p_->path.size() && p_->path.back() == '/' ? "" : "/") + p_->entries[p_->next++];
  return const_cast<FS*>(p_->owner)->open(child.c_str(), mode);
}
String File::getNextFileName() { bool d; return getNextFileName(&d); }
String File::getNextFileName(bool* isDir) {
  if (!p_ || !p_->dir || p_->next >= p_->entries.size()) return String();
  std::string child = p_->path + (p_->path.size() && p_->path.back() == '/' ? "" : "/") + p_->entries[p_->next++];
  struct stat st;
  if (isDir) *isDir = ::stat(p_->owner->hostPath(child.c_str()).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
  return String(child);
}
void File::rewindDirectory() { if (p_) p_->next = 0; }

bool LittleFSFS::begin(bool, const char*, uint8_t, const char*) {
  ::mkdir(dassim::dataDir().c_str(), 0755);
  ::mkdir(root().c_str(), 0755);
  mounted_ = true;
  return true;
}
static void removeTree(const std::string& p) {
  if (DIR* d = ::opendir(p.c_str())) {
    while (dirent* e = ::readdir(d)) {
      std::string n = e->d_name;
      if (n == "." || n == "..") continue;
      std::string c = p + "/" + n;
      struct stat st;
      if (::lstat(c.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) { removeTree(c); ::rmdir(c.c_str()); }
      else ::unlink(c.c_str());
    }
    ::closedir(d);
  }
}
bool LittleFSFS::format() { removeTree(root()); return true; }
size_t LittleFSFS::totalBytes() { return 0x360000; }
static size_t treeSize(const std::string& p) {
  size_t total = 0;
  if (DIR* d = ::opendir(p.c_str())) {
    while (dirent* e = ::readdir(d)) {
      std::string n = e->d_name;
      if (n == "." || n == "..") continue;
      std::string c = p + "/" + n;
      struct stat st;
      if (::lstat(c.c_str(), &st) != 0) continue;
      total += S_ISDIR(st.st_mode) ? treeSize(c) : (((size_t)st.st_size + 4095) / 4096) * 4096;  // 4 KB blocks
    }
    ::closedir(d);
  }
  return total;
}
size_t LittleFSFS::usedBytes() { return treeSize(root()); }

}  // namespace fs

fs::LittleFSFS LittleFS;
