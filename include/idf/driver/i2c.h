// Legacy ESP-IDF I2C driver (driver/i2c.h) for DasSim's pretend I2C bus.
#pragma once
#include "driver/i2c_types.h"
#include "freertos/FreeRTOS.h"
#define _DRIVER_I2C_H_

#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  i2c_mode_t mode;
  int sda_io_num;
  int scl_io_num;
  bool sda_pullup_en;
  bool scl_pullup_en;
  union {
    struct { uint32_t clk_speed; } master;
    struct { uint8_t addr_10bit_en; uint16_t slave_addr; uint32_t maximum_speed; } slave;
  };
  uint32_t clk_flags;
} i2c_config_t;
typedef void* i2c_cmd_handle_t;
esp_err_t i2c_param_config(i2c_port_t port, const i2c_config_t* conf);
esp_err_t i2c_driver_install(i2c_port_t port, i2c_mode_t mode, size_t rx, size_t tx, int flags);
esp_err_t i2c_driver_delete(i2c_port_t port);
esp_err_t i2c_master_write_to_device(i2c_port_t port, uint8_t addr, const uint8_t* data, size_t len, TickType_t wait);
esp_err_t i2c_master_read_from_device(i2c_port_t port, uint8_t addr, uint8_t* data, size_t len, TickType_t wait);
esp_err_t i2c_master_write_read_device(i2c_port_t port, uint8_t addr, const uint8_t* wdata, size_t wlen,
                                       uint8_t* rdata, size_t rlen, TickType_t wait);
#ifdef __cplusplus
}
#endif
