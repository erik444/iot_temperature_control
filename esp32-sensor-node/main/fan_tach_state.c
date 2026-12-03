#include "fan_tach_state.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex;
static float s_rpm;
static bool s_has_value = false;

void fan_tach_state_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
}

void fan_tach_state_set(float rpm)
{
    if (xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
        s_rpm = rpm;
        s_has_value = true;
        xSemaphoreGive(s_mutex);
    }
}

bool fan_tach_state_get(float *out_rpm)
{
    bool has_value = false;
    if (xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
        if (s_has_value) {
            *out_rpm = s_rpm;
            has_value = true;
        }
        xSemaphoreGive(s_mutex);
    }
    return has_value;
}
