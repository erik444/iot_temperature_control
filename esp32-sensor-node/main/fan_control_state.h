#pragma once

#include <stdbool.h>

/* Mutex-protected "requested fan speed" — decouples cooling_fan.c from
   whichever component currently decides that number. Today speed_dial.c
   writes here; a future temperature-based controller could write here too
   without cooling_fan.c ever needing to change. */

void fan_control_state_init(void);

void fan_control_state_set(float percent);

/* Returns false if no value has ever been set yet. */
bool fan_control_state_get(float *out_percent);
