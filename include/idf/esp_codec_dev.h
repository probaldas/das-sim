// Espressif esp_codec_dev for DasSim: output plays on the Mac's speakers
// (SDL audio), input records silence (no Mac microphone yet).
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct dassim_codec_dev* esp_codec_dev_handle_t;
typedef struct { int dummy; } audio_codec_data_if_t;
typedef struct { int dummy; } audio_codec_ctrl_if_t;
typedef struct { int dummy; } audio_codec_gpio_if_t;
typedef struct { int dummy; } audio_codec_if_t;
typedef enum { ESP_CODEC_DEV_TYPE_NONE, ESP_CODEC_DEV_TYPE_IN = 1, ESP_CODEC_DEV_TYPE_OUT = 2,
               ESP_CODEC_DEV_TYPE_IN_OUT = 3 } esp_codec_dev_type_t;
typedef struct { esp_codec_dev_type_t dev_type; const audio_codec_if_t* codec_if; const audio_codec_data_if_t* data_if; } esp_codec_dev_cfg_t;
typedef struct { uint8_t bits_per_sample; uint8_t channel; uint16_t channel_mask; uint32_t sample_rate; int mclk_multiple; } esp_codec_dev_sample_info_t;
#define ESP_CODEC_DEV_OK 0
#define ESP_CODEC_DEV_DRV_ERR -1
esp_codec_dev_handle_t esp_codec_dev_new(const esp_codec_dev_cfg_t* cfg);
int esp_codec_dev_open(esp_codec_dev_handle_t dev, esp_codec_dev_sample_info_t* fs);
int esp_codec_dev_close(esp_codec_dev_handle_t dev);
void esp_codec_dev_delete(esp_codec_dev_handle_t dev);
int esp_codec_dev_write(esp_codec_dev_handle_t dev, void* data, int len);
int esp_codec_dev_read(esp_codec_dev_handle_t dev, void* data, int len);
int esp_codec_dev_set_out_vol(esp_codec_dev_handle_t dev, int volume);
int esp_codec_dev_get_out_vol(esp_codec_dev_handle_t dev, int* volume);
int esp_codec_dev_set_out_mute(esp_codec_dev_handle_t dev, bool mute);
int esp_codec_dev_set_in_gain(esp_codec_dev_handle_t dev, float db);
int esp_codec_dev_set_in_mute(esp_codec_dev_handle_t dev, bool mute);
#ifdef __cplusplus
}
#endif
