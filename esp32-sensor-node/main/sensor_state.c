#include "sensor_state.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex;
static sensor_reading_t s_latest;
static bool s_has_reading = false;

void sensor_state_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
}

void sensor_state_set(const sensor_reading_t *reading)
{
    if (xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
        s_latest = *reading;
        s_has_reading = true;
        xSemaphoreGive(s_mutex);
    }
}

bool sensor_state_get(sensor_reading_t *out_reading)
{
    bool has_reading = false;
    if (xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
        if (s_has_reading) {
            *out_reading = s_latest;
            has_reading = true;
        }
        xSemaphoreGive(s_mutex);
    }
    return has_reading;
}
