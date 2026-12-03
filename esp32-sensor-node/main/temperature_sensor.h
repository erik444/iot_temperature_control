#pragma once

/* BME280/BMP280 temperature (+ humidity, if present) driver behind the
   fixed temperature_sensor_* slot used by sensor_task.c. Detects which of
   the two pin-compatible chips is actually populated via its chip ID
   register at init, since board vendors sell the same breakout PCB with
   either one. Talks to the sensor over i2c_driver.c. Swapping to a
   different physical sensor later means replacing this file (and, if the
   new part needs a different bus, swapping i2c_driver.c for a different
   bus driver too) without touching sensor_task.c, sensor_state.c, or
   anything downstream of sensor_state. */

void temperature_sensor_init(void);
void temperature_sensor_handler(void);
