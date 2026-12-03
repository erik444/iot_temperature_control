#pragma once

/* Measures the fan's RPM via its tach (pin 3) signal, using the PCNT
   hardware pulse counter. Part of the sensor (input) task -- this is a
   measurement, distinct from cooling_fan.c which only issues the PWM
   command (output). */

void fan_tach_init(void);
void fan_tach_handler(void);
