#include "fan_control_state.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex;
static float s_percent;
static bool s_has_value = false;

void fan_control_state_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
}

void fan_control_state_set(float percent)
{
    if (xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
        s_percent = percent;
        s_has_value = true;
        xSemaphoreGive(s_mutex);
    }
}

bool fan_control_state_get(float *out_percent)
{
    bool has_value = false;
    if (xSemaphoreTake(s_mutex, portMAX_DELAY) == pdTRUE) {
        if (s_has_value) {
            *out_percent = s_percent;
            has_value = true;
        }
        xSemaphoreGive(s_mutex);
    }
    return has_value;
}
