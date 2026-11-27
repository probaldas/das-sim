// Arduino FS (File / FS) for the Mac (DasSim): a flash file system becomes a
// real folder, <data dir>/<fs name>/, so you can open it in Finder.
#pragma once
#include <cstdio>
#include <memory>
#include <string>
#include "Stream.h"

namespace fs {

enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };

#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"

class FileImpl;
typedef std::shared_ptr<FileImpl> FileImplPtr;

class File : public Stream {
 public:
  File() = default;
  explicit File(FileImplPtr p) : p_(std::move(p)) {}
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t n) override;
  using Print::write;
  int available() override;
  int read() override;
  int peek() override;
  void flush() override;
  size_t read(uint8_t* buf, size_t n);
  size_t readBytes(char* buf, size_t n) { return read((uint8_t*)buf, n); }
  bool seek(uint32_t pos, SeekMode mode);
  bool seek(uint32_t pos) { return seek(pos, SeekSet); }
  size_t position() const;
  size_t size() const;
  bool setBufferSize(size_t) { return true; }
  void close();
  operator bool() const;
  time_t getLastWrite();
  const char* path() const;
  const char* name() const;
  bool isDirectory() const;
  File openNextFile(const char* mode = FILE_READ);
  String getNextFileName();
  String getNextFileName(bool* isDir);
  void rewindDirectory();

 private:
  FileImplPtr p_;
};

class FS {
 public:
  explicit FS(const char* name) : name_(name) {}
  File open(const char* path, const char* mode = FILE_READ, bool create = false);
  File open(const String& path, const char* mode = FILE_READ, bool create = false) { return open(path.c_str(), mode, create); }
  bool exists(const char* path);
  bool exists(const String& path) { return exists(path.c_str()); }
  bool remove(const char* path);
  bool remove(const String& path) { return remove(path.c_str()); }
  bool rename(const char* from, const char* to);
  bool rename(const String& from, const String& to) { return rename(from.c_str(), to.c_str()); }
  bool mkdir(const char* path);
  bool mkdir(const String& path) { return mkdir(path.c_str()); }
  bool rmdir(const char* path);
  bool rmdir(const String& path) { return rmdir(path.c_str()); }
  // Where this file system lives on the Mac.
  std::string root() const;
  std::string hostPath(const char* path) const;

 protected:
  bool mounted_ = false;
  std::string name_;
};

}  // namespace fs

using fs::File;
using fs::FS;
using fs::SeekMode;
using fs::SeekSet;
using fs::SeekCur;
using fs::SeekEnd;
