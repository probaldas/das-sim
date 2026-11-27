// ESP-IDF / ESP32-Arduino bits that firmware calls directly (DasSim).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_TIMEOUT 0x107

uint32_t esp_random(void);
void esp_fill_random(void* buf, size_t len);

// heap_caps: one kind of memory on the Mac, so the caps are ignored.
#define MALLOC_CAP_EXEC (1 << 0)
#define MALLOC_CAP_32BIT (1 << 1)
#define MALLOC_CAP_8BIT (1 << 2)
#define MALLOC_CAP_DMA (1 << 3)
#define MALLOC_CAP_SPIRAM (1 << 10)
#define MALLOC_CAP_INTERNAL (1 << 11)
#define MALLOC_CAP_DEFAULT (1 << 12)
inline void* heap_caps_malloc(size_t n, uint32_t) { return std::malloc(n); }
inline void* heap_caps_calloc(size_t c, size_t n, uint32_t) { return std::calloc(c, n); }
inline void* heap_caps_realloc(void* p, size_t n, uint32_t) { return std::realloc(p, n); }
inline void heap_caps_free(void* p) { std::free(p); }
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_total_size(uint32_t caps);
size_t heap_caps_get_largest_free_block(uint32_t caps);
inline void* ps_malloc(size_t n) { return std::malloc(n); }
inline void* ps_calloc(size_t c, size_t n) { return std::calloc(c, n); }
inline void* ps_realloc(void* p, size_t n) { return std::realloc(p, n); }

typedef enum { ESP_MAC_WIFI_STA, ESP_MAC_WIFI_SOFTAP, ESP_MAC_BT, ESP_MAC_ETH, ESP_MAC_BASE = ESP_MAC_WIFI_STA } esp_mac_type_t;
esp_err_t esp_read_mac(uint8_t* mac, esp_mac_type_t type);
esp_err_t esp_efuse_mac_get_default(uint8_t* mac);

void esp_restart(void);
int64_t esp_timer_get_time(void);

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
