// NVS for DasSim: stored in the same files as Arduino Preferences
// (<data dir>/nvs/<namespace>.nvs).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef uint32_t nvs_handle_t;
typedef nvs_handle_t nvs_handle;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;
typedef nvs_open_mode_t nvs_open_mode;
esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* out);
esp_err_t nvs_open_from_partition(const char* part, const char* ns, nvs_open_mode_t mode, nvs_handle_t* out);
void nvs_close(nvs_handle_t h);
esp_err_t nvs_commit(nvs_handle_t h);
esp_err_t nvs_erase_key(nvs_handle_t h, const char* key);
esp_err_t nvs_erase_all(nvs_handle_t h);
#define DASSIM_NVS_INT(suffix, type) \
  esp_err_t nvs_set_##suffix(nvs_handle_t h, const char* key, type value); \
  esp_err_t nvs_get_##suffix(nvs_handle_t h, const char* key, type* out);
DASSIM_NVS_INT(i8, int8_t)
DASSIM_NVS_INT(u8, uint8_t)
DASSIM_NVS_INT(i16, int16_t)
DASSIM_NVS_INT(u16, uint16_t)
DASSIM_NVS_INT(i32, int32_t)
DASSIM_NVS_INT(u32, uint32_t)
DASSIM_NVS_INT(i64, int64_t)
DASSIM_NVS_INT(u64, uint64_t)
#undef DASSIM_NVS_INT
esp_err_t nvs_set_str(nvs_handle_t h, const char* key, const char* value);
esp_err_t nvs_get_str(nvs_handle_t h, const char* key, char* out, size_t* length);
esp_err_t nvs_set_blob(nvs_handle_t h, const char* key, const void* value, size_t length);
esp_err_t nvs_get_blob(nvs_handle_t h, const char* key, void* out, size_t* length);
#ifdef __cplusplus
}
#endif
