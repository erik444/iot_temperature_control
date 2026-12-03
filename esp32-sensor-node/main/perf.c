#include "perf.h"

#include "esp_timer.h"

void perf_timer_start(perf_timer_t *timer)
{
    timer->start_us = esp_timer_get_time();
}

int64_t perf_timer_elapsed_us(const perf_timer_t *timer)
{
    return esp_timer_get_time() - timer->start_us;
}
