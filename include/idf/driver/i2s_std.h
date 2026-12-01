// I2S standard mode for DasSim. Channels only carry settings; the sound
// itself goes through esp_codec_dev (played on the Mac's speakers).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "driver/gpio.h"
#include "dassim/idf_shared_types.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef enum { I2S_ROLE_MASTER, I2S_ROLE_SLAVE } i2s_role_t;
typedef enum { I2S_DATA_BIT_WIDTH_8BIT = 8, I2S_DATA_BIT_WIDTH_16BIT = 16, I2S_DATA_BIT_WIDTH_24BIT = 24,
               I2S_DATA_BIT_WIDTH_32BIT = 32 } i2s_data_bit_width_t;
typedef enum { I2S_SLOT_BIT_WIDTH_AUTO = 0, I2S_SLOT_BIT_WIDTH_16BIT = 16, I2S_SLOT_BIT_WIDTH_32BIT = 32 } i2s_slot_bit_width_t;
typedef enum { I2S_SLOT_MODE_MONO = 1, I2S_SLOT_MODE_STEREO = 2 } i2s_slot_mode_t;
typedef enum { I2S_STD_SLOT_LEFT = 1, I2S_STD_SLOT_RIGHT = 2, I2S_STD_SLOT_BOTH = 3 } i2s_std_slot_mask_t;
typedef enum { I2S_CLK_SRC_DEFAULT = 0 } i2s_clock_src_t;
typedef enum { I2S_MCLK_MULTIPLE_128 = 128, I2S_MCLK_MULTIPLE_256 = 256, I2S_MCLK_MULTIPLE_384 = 384 } i2s_mclk_multiple_t;
typedef struct dassim_i2s_chan* i2s_chan_handle_t;
typedef struct {
  i2s_port_t id; i2s_role_t role; uint32_t dma_desc_num; uint32_t dma_frame_num; bool auto_clear;
  bool auto_clear_before_cb; bool allow_pd; int intr_priority;
} i2s_chan_config_t;
typedef struct { uint32_t sample_rate_hz; i2s_clock_src_t clk_src; i2s_mclk_multiple_t mclk_multiple; } i2s_std_clk_config_t;
typedef struct {
  i2s_data_bit_width_t data_bit_width; i2s_slot_bit_width_t slot_bit_width; i2s_slot_mode_t slot_mode;
  i2s_std_slot_mask_t slot_mask; uint32_t ws_width; bool ws_pol; bool bit_shift; bool left_align; bool big_endian;
  bool bit_order_lsb;
} i2s_std_slot_config_t;
typedef struct {
  gpio_num_t mclk; gpio_num_t bclk; gpio_num_t ws; gpio_num_t dout; gpio_num_t din;
  struct { uint32_t mclk_inv : 1; uint32_t bclk_inv : 1; uint32_t ws_inv : 1; } invert_flags;
} i2s_std_gpio_config_t;
typedef struct { i2s_std_clk_config_t clk_cfg; i2s_std_slot_config_t slot_cfg; i2s_std_gpio_config_t gpio_cfg; } i2s_std_config_t;
#define I2S_CHANNEL_DEFAULT_CONFIG(i2s_num, i2s_role) { (i2s_num), (i2s_role), 6, 240, false, false, false, 0 }
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) { (rate), I2S_CLK_SRC_DEFAULT, I2S_MCLK_MULTIPLE_256 }
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits, mode) \
  { (bits), I2S_SLOT_BIT_WIDTH_AUTO, (mode), I2S_STD_SLOT_BOTH, (uint32_t)(bits), false, true, false, false, false }
#define I2S_STD_MSB_SLOT_DEFAULT_CONFIG I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG
esp_err_t i2s_new_channel(const i2s_chan_config_t* cfg, i2s_chan_handle_t* tx, i2s_chan_handle_t* rx);
esp_err_t i2s_del_channel(i2s_chan_handle_t h);
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t h, const i2s_std_config_t* cfg);
esp_err_t i2s_channel_reconfig_std_clock(i2s_chan_handle_t h, const i2s_std_clk_config_t* cfg);
esp_err_t i2s_channel_enable(i2s_chan_handle_t h);
esp_err_t i2s_channel_disable(i2s_chan_handle_t h);
esp_err_t i2s_channel_write(i2s_chan_handle_t h, const void* src, size_t size, size_t* written, uint32_t timeout_ms);
esp_err_t i2s_channel_read(i2s_chan_handle_t h, void* dest, size_t size, size_t* read, uint32_t timeout_ms);
#ifdef __cplusplus
}
#endif
