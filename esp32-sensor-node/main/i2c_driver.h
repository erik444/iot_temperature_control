#pragma once

#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

/* Generic, reusable I2C register-access driver built on ESP-IDF's i2c_master
   API. Knows nothing about any specific sensor -- just reads/writes 8-bit
   registers on a device address over the shared bus. Handle-based so
   multiple independent I2C devices can share the bus, each with their own
   handle, without touching this file. */

typedef struct i2c_driver i2c_driver_t;

typedef struct {
    int sda_gpio;
    int scl_gpio;
    uint32_t freq_hz;
    uint8_t device_addr; /* 7-bit I2C address */
} i2c_driver_config_t;

/* Creates the shared I2C bus on the first call (using this config's
   sda_gpio/scl_gpio/freq_hz) and attaches a new device at device_addr,
   returning a handle for it. Every call after the first reuses the existing
   bus -- sda_gpio/scl_gpio/freq_hz are only honored on the very first call, a
   known simplification since this project only ever wires one I2C bus. */
esp_err_t i2c_driver_init(const i2c_driver_config_t *config, i2c_driver_t **out_handle);

/* Reads len bytes starting at reg_addr into data, guarded by a mutex shared
   across every device on the bus. */
esp_err_t i2c_driver_read_reg(i2c_driver_t *handle, uint8_t reg_addr, uint8_t *data, size_t len);

/* Writes a single byte to reg_addr, guarded by the same shared bus mutex. */
esp_err_t i2c_driver_write_reg(i2c_driver_t *handle, uint8_t reg_addr, uint8_t data);
