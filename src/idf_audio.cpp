// ESP-IDF audio for DasSim. I2S channels only hold settings; esp_codec_dev
// output plays on the Mac's speakers through SDL audio, and input "records"
// silence at the real pace (no Mac microphone yet). Writes and reads take as
// long as the sound would on the watch, so audio tasks keep their timing.
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#include "esp_codec_dev_defaults.h"
#include "esp_dsp.h"

// ---- I2S -----------------------------------------------------------------------
struct dassim_i2s_chan { uint32_t rate = 16000; };
extern "C" esp_err_t i2s_new_channel(const i2s_chan_config_t*, i2s_chan_handle_t* tx, i2s_chan_handle_t* rx) {
  if (tx) *tx = new dassim_i2s_chan;
  if (rx) *rx = new dassim_i2s_chan;
  return ESP_OK;
}
extern "C" esp_err_t i2s_del_channel(i2s_chan_handle_t h) { delete h; return ESP_OK; }
extern "C" esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t h, const i2s_std_config_t* cfg) {
  if (h && cfg) h->rate = cfg->clk_cfg.sample_rate_hz;
  return ESP_OK;
}
extern "C" esp_err_t i2s_channel_reconfig_std_clock(i2s_chan_handle_t h, const i2s_std_clk_config_t* cfg) {
  if (h && cfg) h->rate = cfg->sample_rate_hz;
  return ESP_OK;
}
extern "C" esp_err_t i2s_channel_enable(i2s_chan_handle_t) { return ESP_OK; }
extern "C" esp_err_t i2s_channel_disable(i2s_chan_handle_t) { return ESP_OK; }
extern "C" esp_err_t i2s_channel_write(i2s_chan_handle_t h, const void*, size_t n, size_t* w, uint32_t) {
  // Raw I2S is stereo 16-bit here; just keep the pace.
  std::this_thread::sleep_for(std::chrono::microseconds((long long)n * 1000000 / 4 / (h ? h->rate : 16000)));
  if (w) *w = n;
  return ESP_OK;
}
extern "C" esp_err_t i2s_channel_read(i2s_chan_handle_t h, void* d, size_t n, size_t* r, uint32_t) {
  std::memset(d, 0, n);
  std::this_thread::sleep_for(std::chrono::microseconds((long long)n * 1000000 / 4 / (h ? h->rate : 16000)));
  if (r) *r = n;
  return ESP_OK;
}

// ---- esp_codec_dev ---------------------------------------------------------------
static audio_codec_data_if_t g_dataIf;
static audio_codec_ctrl_if_t g_ctrlIf;
static audio_codec_gpio_if_t g_gpioIf;
static audio_codec_if_t g_codecIf;
extern "C" const audio_codec_data_if_t* audio_codec_new_i2s_data(audio_codec_i2s_cfg_t*) { return &g_dataIf; }
extern "C" const audio_codec_ctrl_if_t* audio_codec_new_i2c_ctrl(audio_codec_i2c_cfg_t*) { return &g_ctrlIf; }
extern "C" const audio_codec_gpio_if_t* audio_codec_new_gpio(void) { return &g_gpioIf; }
extern "C" const audio_codec_if_t* es8311_codec_new(es8311_codec_cfg_t*) { return &g_codecIf; }
extern "C" int audio_codec_delete_codec_if(const audio_codec_if_t*) { return 0; }
extern "C" int audio_codec_delete_ctrl_if(const audio_codec_ctrl_if_t*) { return 0; }
extern "C" int audio_codec_delete_data_if(const audio_codec_data_if_t*) { return 0; }
extern "C" int audio_codec_delete_gpio_if(const audio_codec_gpio_if_t*) { return 0; }

struct dassim_codec_dev {
  std::mutex m;
  esp_codec_dev_sample_info_t fs{16, 1, 0, 16000, 0};
  SDL_AudioDeviceID out = 0;
  int volume = 60;
  bool muted = false;
};

extern "C" esp_codec_dev_handle_t esp_codec_dev_new(const esp_codec_dev_cfg_t*) { return new dassim_codec_dev; }
extern "C" int esp_codec_dev_open(esp_codec_dev_handle_t d, esp_codec_dev_sample_info_t* fs) {
  if (!d || !fs) return ESP_CODEC_DEV_DRV_ERR;
  std::lock_guard<std::mutex> l(d->m);
  d->fs = *fs;
  if (d->out) { SDL_CloseAudioDevice(d->out); d->out = 0; }
  if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
  SDL_AudioSpec want{}, have{};
  want.freq = (int)fs->sample_rate;
  want.format = AUDIO_S16SYS;
  want.channels = fs->channel ? fs->channel : 1;
  want.samples = 1024;
  d->out = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (d->out) SDL_PauseAudioDevice(d->out, 0);
  else std::printf("[DasSim] no audio output: %s\n", SDL_GetError());
  return ESP_CODEC_DEV_OK;
}
extern "C" int esp_codec_dev_close(esp_codec_dev_handle_t d) {
  if (!d) return ESP_CODEC_DEV_DRV_ERR;
  std::lock_guard<std::mutex> l(d->m);
  if (d->out) { SDL_CloseAudioDevice(d->out); d->out = 0; }
  return ESP_CODEC_DEV_OK;
}
extern "C" void esp_codec_dev_delete(esp_codec_dev_handle_t d) { esp_codec_dev_close(d); delete d; }

static long long durationUs(const esp_codec_dev_sample_info_t& fs, int bytes) {
  int frame = (fs.bits_per_sample / 8) * (fs.channel ? fs.channel : 1);
  return frame && fs.sample_rate ? (long long)bytes / frame * 1000000 / fs.sample_rate : 0;
}

extern "C" int esp_codec_dev_write(esp_codec_dev_handle_t d, void* data, int len) {
  if (!d || len <= 0) return ESP_CODEC_DEV_DRV_ERR;
  long long us;
  {
    std::lock_guard<std::mutex> l(d->m);
    us = durationUs(d->fs, len);
    if (d->out && !d->muted && d->fs.bits_per_sample == 16) {
      // The ES8311's volume is 0..100; scale the samples like it would.
      std::vector<int16_t> s((size_t)len / 2);
      std::memcpy(s.data(), data, s.size() * 2);
      float g = d->volume / 100.0f;
      for (auto& v : s) v = (int16_t)std::lround(v * g);
      SDL_QueueAudio(d->out, s.data(), (Uint32)(s.size() * 2));
    }
  }
  // Block about as long as the watch's DMA would, keeping a little queued.
  std::this_thread::sleep_for(std::chrono::microseconds(std::max(0LL, us - 20000)));
  return ESP_CODEC_DEV_OK;
}
extern "C" int esp_codec_dev_read(esp_codec_dev_handle_t d, void* data, int len) {
  if (!d || len <= 0) return ESP_CODEC_DEV_DRV_ERR;
  long long us;
  { std::lock_guard<std::mutex> l(d->m); us = durationUs(d->fs, len); }
  std::memset(data, 0, (size_t)len);
  std::this_thread::sleep_for(std::chrono::microseconds(us));
  return ESP_CODEC_DEV_OK;
}
extern "C" int esp_codec_dev_set_out_vol(esp_codec_dev_handle_t d, int v) {
  if (!d) return ESP_CODEC_DEV_DRV_ERR;
  std::lock_guard<std::mutex> l(d->m);
  d->volume = std::clamp(v, 0, 100);
  return ESP_CODEC_DEV_OK;
}
extern "C" int esp_codec_dev_get_out_vol(esp_codec_dev_handle_t d, int* v) {
  if (!d || !v) return ESP_CODEC_DEV_DRV_ERR;
  std::lock_guard<std::mutex> l(d->m);
  *v = d->volume;
  return ESP_CODEC_DEV_OK;
}
extern "C" int esp_codec_dev_set_out_mute(esp_codec_dev_handle_t d, bool mute) {
  if (!d) return ESP_CODEC_DEV_DRV_ERR;
  std::lock_guard<std::mutex> l(d->m);
  d->muted = mute;
  return ESP_CODEC_DEV_OK;
}
extern "C" int esp_codec_dev_set_in_gain(esp_codec_dev_handle_t, float) { return ESP_CODEC_DEV_OK; }
extern "C" int esp_codec_dev_set_in_mute(esp_codec_dev_handle_t, bool) { return ESP_CODEC_DEV_OK; }

// ---- esp-dsp (radix-2 complex FFT, interleaved re/im, like the real one) --------
static std::vector<float> g_twiddle;  // cos/sin pairs for the largest size seen
extern "C" esp_err_t dsps_fft2r_init_fc32(float* table, int size) {
  if (size <= 0 || (size & (size - 1))) return ESP_ERR_INVALID_ARG;
  (void)table;
  g_twiddle.resize((size_t)size);
  for (int i = 0; i < size / 2; i++) {
    g_twiddle[2 * i] = (float)std::cos(2 * M_PI * i / size);
    g_twiddle[2 * i + 1] = (float)std::sin(2 * M_PI * i / size);
  }
  return ESP_OK;
}
extern "C" void dsps_fft2r_deinit_fc32(void) { g_twiddle.clear(); }
// Decimation in frequency butterflies (natural order in, bit-reversed out),
// matching esp-dsp's dsps_fft2r_fc32 + dsps_bit_rev_fc32 pair.
extern "C" esp_err_t dsps_fft2r_fc32(float* data, int n) {
  if (n <= 0 || (n & (n - 1)) || (int)g_twiddle.size() < n) return ESP_ERR_INVALID_ARG;
  int step = (int)g_twiddle.size() / n;
  for (int len = n; len >= 2; len >>= 1) {
    int half = len / 2, tw = step * (n / len);
    for (int start = 0; start < n; start += len) {
      for (int k = 0; k < half; k++) {
        float c = g_twiddle[2 * (k * tw)], s = g_twiddle[2 * (k * tw) + 1];
        float* a = &data[2 * (start + k)];
        float* b = &data[2 * (start + k + half)];
        float re = a[0] - b[0], im = a[1] - b[1];
        a[0] += b[0]; a[1] += b[1];
        b[0] = re * c + im * s;   // multiply by e^(-j*2*pi*k/len)
        b[1] = im * c - re * s;
      }
    }
  }
  return ESP_OK;
}
extern "C" esp_err_t dsps_bit_rev_fc32(float* data, int n) {
  if (n <= 0 || (n & (n - 1))) return ESP_ERR_INVALID_ARG;
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { std::swap(data[2 * i], data[2 * j]); std::swap(data[2 * i + 1], data[2 * j + 1]); }
  }
  return ESP_OK;
}
extern "C" esp_err_t dsps_cplx2reC_fc32(float*, int) { return ESP_OK; }
extern "C" void dsps_wind_hann_f32(float* w, int len) {
  for (int i = 0; i < len; i++) w[i] = len > 1 ? 0.5f * (1 - (float)std::cos(2 * M_PI * i / (len - 1))) : 1.0f;
}
