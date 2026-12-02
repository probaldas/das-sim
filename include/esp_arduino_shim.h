// ESP-IDF / ESP32-Arduino bits that firmware calls directly (DasSim).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "esp_err.h"
#include "esp_random.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"

// The ESP global (ESP.getFreeHeap() and friends). Numbers mimic the watch:
// 8 MB PSRAM, ~300 KB internal heap, so firmware logs look familiar.
class EspClass {
 public:
  uint64_t getEfuseMac();
  uint32_t getFreeHeap() { return 300 * 1024; }
  uint32_t getHeapSize() { return 320 * 1024; }
  uint32_t getMinFreeHeap() { return 250 * 1024; }
  uint32_t getMaxAllocHeap() { return 200 * 1024; }
  uint32_t getPsramSize() { return 8 * 1024 * 1024; }
  uint32_t getFreePsram() { return 7 * 1024 * 1024; }
  uint32_t getMinFreePsram() { return 6 * 1024 * 1024; }
  uint32_t getMaxAllocPsram() { return 4 * 1024 * 1024; }
  uint32_t getFlashChipSize() { return 16 * 1024 * 1024; }
  uint32_t getCpuFreqMHz() { return 240; }
  const char* getChipModel() { return "ESP32-S3 (DasSim)"; }
  uint8_t getChipRevision() { return 0; }
  uint8_t getChipCores() { return 2; }
  const char* getSdkVersion() { return "DasSim"; }
  uint32_t getSketchSize() { return 0; }
  uint32_t getFreeSketchSpace() { return 0; }
  uint32_t getCycleCount();
  void restart() { esp_restart(); }
  void deepSleep(uint64_t us);
};
extern EspClass ESP;
