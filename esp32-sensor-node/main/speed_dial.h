#pragma once

/* Reads a potentiometer over ADC and writes the result into fan_control_state
   as a 0-100% target -- a manual stand-in for temperature-derived fan control
   until the BME280 exists. Part of the sensor (input) task. */

void speed_dial_init(void);
void speed_dial_handler(void);
