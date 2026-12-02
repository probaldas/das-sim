// ESP-IDF GPIO for DasSim: the same pin table digitalRead()/digitalWrite()
// use, so the StopWatch's button pins (A = 2, B = 1) follow the A/B keys.
// Interrupt handlers are accepted but never fire.
#include <M5GFX.h>
#include "driver/gpio.h"

namespace dassim { int buttonPinAlias(int pin); }  // DasSim.cpp

extern "C" esp_err_t gpio_config(const gpio_config_t*) { return ESP_OK; }
extern "C" esp_err_t gpio_reset_pin(gpio_num_t) { return ESP_OK; }
extern "C" esp_err_t gpio_set_direction(gpio_num_t, gpio_mode_t) { return ESP_OK; }
extern "C" esp_err_t gpio_set_pull_mode(gpio_num_t, gpio_pull_mode_t) { return ESP_OK; }
extern "C" esp_err_t gpio_pullup_en(gpio_num_t) { return ESP_OK; }
extern "C" esp_err_t gpio_pulldown_dis(gpio_num_t) { return ESP_OK; }
extern "C" esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level) {
  if (pin < 0) return ESP_ERR_INVALID_ARG;
  if (level) lgfx::gpio_hi(pin); else lgfx::gpio_lo(pin);
  return ESP_OK;
}
extern "C" int gpio_get_level(gpio_num_t pin) {
  if (pin < 0) return 0;
  int alias = dassim::buttonPinAlias(pin);
  return lgfx::gpio_in(alias >= 0 ? alias : pin) ? 1 : 0;
}
extern "C" esp_err_t gpio_set_intr_type(gpio_num_t, gpio_int_type_t) { return ESP_OK; }
extern "C" esp_err_t gpio_intr_enable(gpio_num_t) { return ESP_OK; }
extern "C" esp_err_t gpio_intr_disable(gpio_num_t) { return ESP_OK; }
extern "C" esp_err_t gpio_install_isr_service(int) { return ESP_OK; }
extern "C" void gpio_uninstall_isr_service(void) {}
extern "C" esp_err_t gpio_isr_handler_add(gpio_num_t, gpio_isr_t, void*) { return ESP_OK; }
extern "C" esp_err_t gpio_isr_handler_remove(gpio_num_t) { return ESP_OK; }
