#include "perf.h"

#include <inttypes.h>
#include <stdio.h>

#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_private/esp_clk.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "perf";

/* Tasks to report. Names that do not exist on this build are skipped.
   Our tasks: sensor_task, output_task, communication_task.
   ESP-IDF tasks: mqtt_task (MQTT client and TLS), tiT (lwIP), wifi, sys_evt (event loop),
   esp_timer, ipc0/ipc1, IDLE0/IDLE1, main. */
static const char *const TASK_NAMES[] = {
    "sensor_task", "output_task", "communication_task", "mqtt_task", "tiT", "wifi",
    "sys_evt", "esp_timer", "main", "IDLE0", "IDLE1", "ipc0", "ipc1",
};

void perf_timer_start(perf_timer_t *timer)
{
    timer->start_core = esp_cpu_get_core_id();
    timer->start_us = esp_timer_get_time();
    timer->start_cycles = esp_cpu_get_cycle_count();
}

int64_t perf_timer_elapsed_us(const perf_timer_t *timer)
{
    return esp_timer_get_time() - timer->start_us;
}

perf_sample_t perf_timer_stop(const perf_timer_t *timer)
{
    /* Read the cycle counter first: it is the more precise value. */
    uint32_t end_cycles = esp_cpu_get_cycle_count();
    int end_core = esp_cpu_get_core_id();
    perf_sample_t sample = {
        .us = esp_timer_get_time() - timer->start_us,
        /* Unsigned subtraction is correct across one counter overflow (about 17 s at 240 MHz). */
        .cycles = end_cycles - timer->start_cycles,
        .cycles_valid = (end_core == timer->start_core),
    };
    return sample;
}

void perf_stats_add(perf_stats_t *stats, const perf_sample_t *sample)
{
    if (stats->count == 0) {
        stats->min_us = sample->us;
        stats->max_us = sample->us;
    }
    if (sample->us < stats->min_us) {
        stats->min_us = sample->us;
    }
    if (sample->us > stats->max_us) {
        stats->max_us = sample->us;
    }
    stats->sum_us += sample->us;
    stats->count++;

    if (sample->cycles_valid) {
        if (stats->cycles_count == 0 || sample->cycles < stats->min_cycles) {
            stats->min_cycles = sample->cycles;
        }
        if (sample->cycles > stats->max_cycles) {
            stats->max_cycles = sample->cycles;
        }
        stats->sum_cycles += sample->cycles;
        stats->cycles_count++;
    } else {
        stats->core_changes++;
    }

    if (stats->count < PERF_STATS_WINDOW) {
        return;
    }

    uint64_t avg_cycles = stats->cycles_count ? stats->sum_cycles / stats->cycles_count : 0;
    ESP_LOGI(TAG,
             "%s n=%" PRIu32 " us min/avg/max=%lld/%lld/%lld cycles min/avg/max=%" PRIu32 "/%" PRIu64
             "/%" PRIu32 " (n=%" PRIu32 ", core changes=%" PRIu32 ", cpu %d MHz)",
             stats->name, stats->count, stats->min_us, stats->sum_us / stats->count, stats->max_us,
             stats->min_cycles, avg_cycles, stats->max_cycles, stats->cycles_count, stats->core_changes,
             esp_clk_cpu_freq() / 1000000);

    const char *name = stats->name;
    *stats = (perf_stats_t){.name = name};
}

void perf_log_reset_reason(void)
{
    static const char *const NAMES[] = {
        [ESP_RST_UNKNOWN] = "unknown",     [ESP_RST_POWERON] = "power-on",     [ESP_RST_EXT] = "external pin",
        [ESP_RST_SW] = "software",         [ESP_RST_PANIC] = "panic",          [ESP_RST_INT_WDT] = "interrupt watchdog",
        [ESP_RST_TASK_WDT] = "task watchdog", [ESP_RST_WDT] = "other watchdog", [ESP_RST_DEEPSLEEP] = "deep sleep",
        [ESP_RST_BROWNOUT] = "brownout",   [ESP_RST_SDIO] = "SDIO",            [ESP_RST_USB] = "USB peripheral",
        [ESP_RST_JTAG] = "JTAG",           [ESP_RST_EFUSE] = "eFuse error",    [ESP_RST_PWR_GLITCH] = "power glitch",
        [ESP_RST_CPU_LOCKUP] = "CPU lockup",
    };
    esp_reset_reason_t reason = esp_reset_reason();
    const char *name = ((size_t)reason < sizeof(NAMES) / sizeof(NAMES[0]) && NAMES[reason]) ? NAMES[reason] : "other";
    ESP_LOGW(TAG, "reset reason: %s (%d)", name, (int)reason);
}

void perf_log_system(void)
{
    ESP_LOGI(TAG, "heap free=%" PRIu32 " min_free=%" PRIu32 " largest_block=%u (bytes)",
             esp_get_free_heap_size(), esp_get_minimum_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));

    /* On ESP-IDF, stack sizes and the high-water mark are in bytes. */
    for (size_t i = 0; i < sizeof(TASK_NAMES) / sizeof(TASK_NAMES[0]); i++) {
        /* FreeRTOS keeps only configMAX_TASK_NAME_LEN - 1 characters of a task name,
           and xTaskGetHandle() asserts on a longer name. Thus look up the cut name. */
        char query[configMAX_TASK_NAME_LEN];
        snprintf(query, sizeof(query), "%s", TASK_NAMES[i]);
        TaskHandle_t handle = xTaskGetHandle(query);
        if (handle == NULL) {
            continue;
        }
        ESP_LOGI(TAG, "stack min_free %-18s %" PRIu32 " bytes", TASK_NAMES[i],
                 (uint32_t)uxTaskGetStackHighWaterMark(handle));
    }
}
