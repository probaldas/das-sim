// Firmware updates (DasSim). Takes the image like the watch does, checks its
// first byte, size and SHA-256, and saves it as <data>/ota/firmware.bin. It is
// never run: see esp_ota_ops.h.
#pragma once
#include <cstdio>
#include <string>
#include "WString.h"

#define UPDATE_ERROR_OK 0
#define UPDATE_ERROR_WRITE 1
#define UPDATE_ERROR_SPACE 4
#define UPDATE_ERROR_SIZE 5
#define UPDATE_ERROR_MAGIC_BYTE 8
#define UPDATE_ERROR_ABORT 12
#define UPDATE_ERROR_SHA256 16
#define UPDATE_SIZE_UNKNOWN 0xFFFFFFFF

class UpdateClass {
 public:
  bool begin(size_t size = UPDATE_SIZE_UNKNOWN);
  bool setSHA256(const char* expected);
  size_t write(uint8_t* data, size_t len);
  bool end(bool evenIfRemaining = false);
  void abort();
  bool hasError() const { return error_ != UPDATE_ERROR_OK; }
  uint8_t getError() const { return error_; }
  const char* errorString() const;
  size_t size() const { return size_; }
  size_t progress() const { return data_.size(); }
  size_t remaining() const { return size_ - data_.size(); }
  bool isRunning() const { return size_ > 0; }
  bool isFinished() const { return data_.size() == size_; }

 private:
  bool fail(uint8_t error);
  size_t size_ = 0;
  uint8_t error_ = UPDATE_ERROR_OK;
  std::string data_, sha256_;
};
extern UpdateClass Update;
