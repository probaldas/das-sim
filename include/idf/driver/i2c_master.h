// New ESP-IDF I2C master driver (driver/i2c_master.h) on DasSim's pretend I2C
// bus. Devices DasSim knows (see src/idf_i2c.cpp) answer; others NACK.
#pragma once
#include "driver/i2c_types.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct dassim_i2c_bus* i2c_master_bus_handle_t;
typedef struct dassim_i2c_dev* i2c_master_dev_handle_t;
typedef struct {
  i2c_port_t i2c_port;
  gpio_num_t sda_io_num;
  gpio_num_t scl_io_num;
  i2c_clock_source_t clk_source;
  uint8_t glitch_ignore_cnt;
  int intr_priority;
  size_t trans_queue_depth;
  struct { uint32_t enable_internal_pullup : 1; uint32_t allow_pd : 1; } flags;
} i2c_master_bus_config_t;
typedef struct {
  i2c_addr_bit_len_t dev_addr_length;
  uint16_t device_address;
  uint32_t scl_speed_hz;
  uint32_t scl_wait_us;
  struct { uint32_t disable_ack_check : 1; } flags;
} i2c_device_config_t;
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t* cfg, i2c_master_bus_handle_t* out);
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t bus);
esp_err_t i2c_master_get_bus_handle(i2c_port_t port, i2c_master_bus_handle_t* out);
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus, const i2c_device_config_t* cfg,
                                    i2c_master_dev_handle_t* out);
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t dev);
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t dev, const uint8_t* data, size_t len, int timeout_ms);
esp_err_t i2c_master_receive(i2c_master_dev_handle_t dev, uint8_t* data, size_t len, int timeout_ms);
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t dev, const uint8_t* wdata, size_t wlen,
                                      uint8_t* rdata, size_t rlen, int timeout_ms);
esp_err_t i2c_master_probe(i2c_master_bus_handle_t bus, uint16_t addr, int timeout_ms);
esp_err_t i2c_master_bus_reset(i2c_master_bus_handle_t bus);
esp_err_t i2c_master_bus_wait_all_done(i2c_master_bus_handle_t bus, int timeout_ms);
#ifdef __cplusplus
}
#endif
