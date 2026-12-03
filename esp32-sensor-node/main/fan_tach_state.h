#pragma once

#include <stdbool.h>

/* Mutex-protected latest fan RPM reading -- written by fan_tach.c, available
   for any future consumer (e.g. mqtt_link telemetry) without that consumer
   needing to know how RPM is measured. */

void fan_tach_state_init(void);

void fan_tach_state_set(float rpm);

/* Returns false if no value has ever been set yet. */
bool fan_tach_state_get(float *out_rpm);
