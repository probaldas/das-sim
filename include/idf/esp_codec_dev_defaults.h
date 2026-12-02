#pragma once
#include "esp_codec_dev.h"
#include "driver/i2s_std.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif
#define ES8311_CODEC_DEFAULT_ADDR 0x30
typedef enum { ESP_CODEC_DEV_WORK_MODE_NONE, ESP_CODEC_DEV_WORK_MODE_ADC = 1, ESP_CODEC_DEV_WORK_MODE_DAC = 2,
               ESP_CODEC_DEV_WORK_MODE_BOTH = 3, ESP_CODEC_DEV_WORK_MODE_LINE = 4 } esp_codec_dec_work_mode_t;
typedef struct { uint8_t port; void* rx_handle; void* tx_handle; } audio_codec_i2s_cfg_t;
typedef struct { uint8_t port; uint8_t addr; void* bus_handle; } audio_codec_i2c_cfg_t;
typedef struct {
  const audio_codec_ctrl_if_t* ctrl_if; const audio_codec_gpio_if_t* gpio_if; esp_codec_dec_work_mode_t codec_mode;
  int16_t pa_pin; bool pa_reverted; struct { float pa_voltage; float codec_dac_voltage; } pa_gain_cfg_dummy;
  bool use_mclk; bool digital_mic; bool invert_mclk; bool invert_sclk; int hw_gain_dummy; bool no_dac_ref; uint16_t mclk_div;
} es8311_codec_cfg_t;
const audio_codec_data_if_t* audio_codec_new_i2s_data(audio_codec_i2s_cfg_t* cfg);
const audio_codec_ctrl_if_t* audio_codec_new_i2c_ctrl(audio_codec_i2c_cfg_t* cfg);
const audio_codec_gpio_if_t* audio_codec_new_gpio(void);
const audio_codec_if_t* es8311_codec_new(es8311_codec_cfg_t* cfg);
int audio_codec_delete_codec_if(const audio_codec_if_t* h);
int audio_codec_delete_ctrl_if(const audio_codec_ctrl_if_t* h);
int audio_codec_delete_data_if(const audio_codec_data_if_t* h);
int audio_codec_delete_gpio_if(const audio_codec_gpio_if_t* h);
#ifdef __cplusplus
}
#endif
