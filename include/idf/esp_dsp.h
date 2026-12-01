// The few esp-dsp routines firmware uses, in portable C (DasSim).
#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif
esp_err_t dsps_fft2r_init_fc32(float* table, int size);
void dsps_fft2r_deinit_fc32(void);
esp_err_t dsps_fft2r_fc32(float* data, int n);
#define dsps_fft2r_fc32_ansi dsps_fft2r_fc32
#define dsps_fft2r_fc32_ae32 dsps_fft2r_fc32
esp_err_t dsps_bit_rev_fc32(float* data, int n);
#define dsps_bit_rev_fc32_ansi dsps_bit_rev_fc32
esp_err_t dsps_cplx2reC_fc32(float* data, int n);
void dsps_wind_hann_f32(float* window, int len);
#ifdef __cplusplus
}
#endif
