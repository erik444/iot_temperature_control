#include "communication_task.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_link.h"
#include "perf.h"

/* Seconds between two heap and stack reports (one loop takes about 1 s). */
#define SYSTEM_REPORT_PERIOD_S 30

static const char *TAG = "communication_task";

static void communication_task_entry(void *pvParameters)
{
    (void)pvParameters;

    ESP_LOGI(TAG, "Communication task running");
    perf_log_system();
    int loops = 0;

    while (1) {
        mqtt_link_handler();
        if (++loops >= SYSTEM_REPORT_PERIOD_S) {
            loops = 0;
            perf_log_system();
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void communication_task_start(void)
{
    xTaskCreate(communication_task_entry, "communication_task", 4096, NULL, 5, NULL);
}
