// Espressif's i2c_bus component (esp-iot-solution) on DasSim's pretend I2C bus.
#pragma once
#define _I2C_BUS_H_
#include "driver/i2c.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef void* i2c_bus_handle_t;
typedef void* i2c_bus_device_handle_t;
#define NULL_I2C_MEM_ADDR 0xFF
#define NULL_I2C_DEV_ADDR 0xFF
i2c_bus_handle_t i2c_bus_create(i2c_port_t port, const i2c_config_t* conf);
esp_err_t i2c_bus_delete(i2c_bus_handle_t* bus);
uint8_t i2c_bus_scan(i2c_bus_handle_t bus, uint8_t* buf, uint8_t num);
uint32_t i2c_bus_get_current_clk_speed(i2c_bus_handle_t bus);
i2c_master_bus_handle_t i2c_bus_get_internal_bus_handle(i2c_bus_handle_t bus);
i2c_bus_device_handle_t i2c_bus_device_create(i2c_bus_handle_t bus, uint8_t addr, uint32_t clk_speed);
esp_err_t i2c_bus_device_delete(i2c_bus_device_handle_t* dev);
uint8_t i2c_bus_device_get_address(i2c_bus_device_handle_t dev);
esp_err_t i2c_bus_read_byte(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t* data);
esp_err_t i2c_bus_read_bytes(i2c_bus_device_handle_t dev, uint8_t mem, size_t len, uint8_t* data);
esp_err_t i2c_bus_read_bit(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t bit, uint8_t* data);
esp_err_t i2c_bus_write_byte(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t data);
esp_err_t i2c_bus_write_bytes(i2c_bus_device_handle_t dev, uint8_t mem, size_t len, const uint8_t* data);
esp_err_t i2c_bus_write_bit(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t bit, uint8_t data);
esp_err_t i2c_bus_read_reg16(i2c_bus_device_handle_t dev, uint16_t mem, size_t len, uint8_t* data);
esp_err_t i2c_bus_write_reg16(i2c_bus_device_handle_t dev, uint16_t mem, size_t len, const uint8_t* data);
#ifdef __cplusplus
}
#endif
