#pragma once

/* Creates the sensor FreeRTOS task, which owns every input component
   (currently just the placeholder for the BME280 temperature sensor).
   Call once from app_run(). */
void sensor_task_start(void);
