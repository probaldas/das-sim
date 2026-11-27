#pragma once
#include "FS.h"

namespace fs {
class LittleFSFS : public FS {
 public:
  LittleFSFS() : FS("littlefs") {}
  bool begin(bool formatOnFail = false, const char* basePath = "/littlefs", uint8_t maxOpenFiles = 10,
             const char* partitionLabel = "spiffs");
  bool format();
  size_t totalBytes();  // the watch's 3.4 MB data partition, so "x% used" looks real
  size_t usedBytes();
  void end() { mounted_ = false; }
};
}  // namespace fs
extern fs::LittleFSFS LittleFS;
using fs::LittleFSFS;
