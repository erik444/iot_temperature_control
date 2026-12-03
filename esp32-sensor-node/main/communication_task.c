#include "communication_task.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_link.h"

static const char *TAG = "communication_task";

static void communication_task_entry(void *pvParameters)
{
    (void)pvParameters;

    ESP_LOGI(TAG, "Communication task running");

    while (1) {
        mqtt_link_handler();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void communication_task_start(void)
{
    xTaskCreate(communication_task_entry, "communication_task", 4096, NULL, 5, NULL);
}
