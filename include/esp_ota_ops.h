// The two firmware slots, pretended (DasSim). The Mac program can't be replaced
// by an ESP32 image, so an "installed" update is only remembered: after the
// restart the same program runs again, as if the new version had started and
// then been rolled back, unless DASSIM_OTA_TRIAL=1 is set (see Update.cpp).
#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uint32_t address, size; char label[17]; } esp_partition_t;
typedef enum {
  ESP_OTA_IMG_NEW = 0, ESP_OTA_IMG_PENDING_VERIFY = 1, ESP_OTA_IMG_VALID = 2,
  ESP_OTA_IMG_INVALID = 3, ESP_OTA_IMG_ABORTED = 4, ESP_OTA_IMG_UNDEFINED = -1,
} esp_ota_img_states_t;

const esp_partition_t* esp_ota_get_running_partition(void);
esp_err_t esp_ota_get_state_partition(const esp_partition_t* partition, esp_ota_img_states_t* state);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);

#ifdef __cplusplus
}
#endif
