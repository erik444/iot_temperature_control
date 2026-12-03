#include "output_task.h"

#include "cooling_fan.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "status_led.h"

static void output_task_entry(void *pvParameters)
{
    (void)pvParameters;

    while (1) {
        status_led_handler();
        cooling_fan_handler();
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BLINK_PERIOD));
    }
}

void output_task_start(void)
{
    xTaskCreate(output_task_entry, "output_task", 4096, NULL, 5, NULL);
}
