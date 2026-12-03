#include "sensor_task.h"

#include "esp_log.h"
#include "fan_tach.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "speed_dial.h"
#include "temperature_sensor.h"

static const char *TAG = "sensor_task";

static void sensor_task_entry(void *pvParameters)
{
    (void)pvParameters;

    ESP_LOGI(TAG, "Sensor task running");

    while (1) {
        speed_dial_handler();
        fan_tach_handler();
        temperature_sensor_handler();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void sensor_task_start(void)
{
    xTaskCreate(sensor_task_entry, "sensor_task", 4096, NULL, 5, NULL);
}
