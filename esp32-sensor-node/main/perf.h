#pragma once

#include <stdint.h>

/* Timing helper for short code paths, for example an I2C transaction or an
   MQTT publish call.
   It records two values:
   - microseconds from esp_timer (one clock for the full chip), and
   - CPU cycles from the cycle counter of the core that runs the task.
   Each core has its own cycle counter. The tasks are not pinned to a core,
   and FreeRTOS can move a task to the other core while it waits. Thus a
   cycle value is valid only if the task stays on the same core. The timer
   records the core at the start and at the end and marks a change. */

typedef struct {
    int64_t start_us;
    uint32_t start_cycles;
    int start_core;
} perf_timer_t;

typedef struct {
    int64_t us;
    uint32_t cycles;
    int cycles_valid; /* 0 if the task moved to the other core */
} perf_sample_t;

/* Statistics over a window of samples (min, average, max). */
typedef struct {
    const char *name;
    uint32_t count;
    uint32_t cycles_count;
    uint32_t core_changes;
    int64_t min_us;
    int64_t max_us;
    int64_t sum_us;
    uint32_t min_cycles;
    uint32_t max_cycles;
    uint64_t sum_cycles;
} perf_stats_t;

/* Number of samples in one statistics window. One sample each second gives one summary each minute. */
#define PERF_STATS_WINDOW 60

void perf_timer_start(perf_timer_t *timer);

/* Elapsed time since perf_timer_start(), in microseconds. */
int64_t perf_timer_elapsed_us(const perf_timer_t *timer);

/* Elapsed time and CPU cycles since perf_timer_start(). */
perf_sample_t perf_timer_stop(const perf_timer_t *timer);

/* Adds one sample. After PERF_STATS_WINDOW samples, logs one summary line and starts a new window. */
void perf_stats_add(perf_stats_t *stats, const perf_sample_t *sample);

/* Logs the cause of the last reset (power-on, panic, watchdog, brownout, ...). Call once at boot. */
void perf_log_reset_reason(void);

/* Logs the free heap, the minimum free heap since boot, the largest free block,
   and the stack high-water mark (minimum free stack since start) of each known task. */
void perf_log_system(void);
