#pragma once

#include <stdint.h>

/* Tiny timing helper, used by any component that wants to log how long a
   code path takes -- e.g. an I2C transaction or an MQTT publish call.
   Built on esp_timer's microsecond-resolution hardware timer rather than
   a raw CPU cycle counter: esp_timer_get_time() already returns real
   elapsed time in microseconds with no clock-frequency math needed to
   interpret it. */

typedef struct {
    int64_t start_us;
} perf_timer_t;

void perf_timer_start(perf_timer_t *timer);

/* Elapsed time since perf_timer_start() was called, in microseconds. */
int64_t perf_timer_elapsed_us(const perf_timer_t *timer);
