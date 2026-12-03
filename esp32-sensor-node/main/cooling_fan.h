#pragma once

/* One-time hardware setup. Call once from app_run() before the output task starts. */
void cooling_fan_init(void);

/* Reads the shared sensor_state and adjusts the fan's PWM duty accordingly.
   Called periodically by the output task's own loop — this function does not
   delay/block. Safe to call before any real sensor reading exists yet (falls
   back to fan off). */
void cooling_fan_handler(void);
