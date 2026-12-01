// ESP_LOGx for DasSim: printed to the serial log like on the watch.
#pragma once
#include <stdio.h>
#include <stdint.h>
#include "esp_err.h"
#include "sdkconfig.h"
#include "dassim/idf_shared_types.h"

#ifdef __cplusplus
extern "C" {
#endif
void esp_log_level_set(const char* tag, esp_log_level_t level);
void dassim_esp_log(esp_log_level_t level, const char* tag, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
uint32_t esp_log_timestamp(void);
#ifdef __cplusplus
}
#endif

#define ESP_LOGE(tag, fmt, ...) dassim_esp_log(ESP_LOG_ERROR, tag, fmt, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) dassim_esp_log(ESP_LOG_WARN, tag, fmt, ##__VA_ARGS__)
#define ESP_LOGI(tag, fmt, ...) dassim_esp_log(ESP_LOG_INFO, tag, fmt, ##__VA_ARGS__)
#define ESP_LOGD(tag, fmt, ...) dassim_esp_log(ESP_LOG_DEBUG, tag, fmt, ##__VA_ARGS__)
#define ESP_LOGV(tag, fmt, ...) dassim_esp_log(ESP_LOG_VERBOSE, tag, fmt, ##__VA_ARGS__)
#define ESP_EARLY_LOGE ESP_LOGE
#define ESP_EARLY_LOGW ESP_LOGW
#define ESP_EARLY_LOGI ESP_LOGI
#define ESP_LOG_BUFFER_HEX(tag, buf, len) ((void)0)
#define ESP_LOG_BUFFER_HEXDUMP(tag, buf, len, level) ((void)0)
