// Espressif's fast JPEG decoder (esp_new_jpeg) for the Mac (DasSim). The real
// one is a closed library for ESP32 chips; this has the same calls and decodes
// with macOS's ImageIO. Whole pictures only: no scaling, clipping, rotating or
// block mode.
#pragma once
#include "esp_jpeg_common.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef void* jpeg_dec_handle_t;

typedef struct {
  jpeg_pixel_format_t output_type;  // RGB565_BE, RGB565_LE or RGB888
  jpeg_resolution_t scale;
  jpeg_resolution_t clipper;
  jpeg_rotate_t rotate;
  bool block_enable;
} jpeg_dec_config_t;

#define DEFAULT_JPEG_DEC_CONFIG() \
  { JPEG_PIXEL_FORMAT_RGB888, {0, 0}, {0, 0}, JPEG_ROTATE_0D, false }

typedef struct {
  uint16_t width, height;
} jpeg_dec_header_info_t;

typedef struct {
  uint8_t* inbuf;
  int inbuf_len;
  int inbuf_remain;
  uint8_t* outbuf;
  int out_size;
} jpeg_dec_io_t;

jpeg_error_t jpeg_dec_open(jpeg_dec_config_t* config, jpeg_dec_handle_t* jpeg_dec);
jpeg_error_t jpeg_dec_parse_header(jpeg_dec_handle_t jpeg_dec, jpeg_dec_io_t* io, jpeg_dec_header_info_t* out_info);
jpeg_error_t jpeg_dec_get_outbuf_len(jpeg_dec_handle_t jpeg_dec, int* outbuf_len);
jpeg_error_t jpeg_dec_process(jpeg_dec_handle_t jpeg_dec, jpeg_dec_io_t* io);
jpeg_error_t jpeg_dec_close(jpeg_dec_handle_t jpeg_dec);

#ifdef __cplusplus
}
#endif
