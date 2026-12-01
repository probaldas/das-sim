// ESP-IDF types that M5Unified's Mac build also declares (m5unified_common.h).
// DasSim patches M5Unified to take them from here, so ESP-IDF firmware can
// include both M5Unified-aware libraries and DasSim's ESP-IDF headers.
#pragma once
#ifndef DASSIM_IDF_SHARED_TYPES
#define DASSIM_IDF_SHARED_TYPES
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
  ESP_LOG_NONE, ESP_LOG_ERROR, ESP_LOG_WARN, ESP_LOG_INFO, ESP_LOG_DEBUG, ESP_LOG_VERBOSE
} esp_log_level_t;
typedef enum { I2S_NUM_0 = 0, I2S_NUM_1 = 1, I2S_NUM_MAX, I2S_NUM_AUTO } i2s_port_t;
#ifdef __cplusplus
}
#endif
#endif
