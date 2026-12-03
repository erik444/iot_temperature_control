#pragma once

/* Creates the communication FreeRTOS task, which owns every link component
   (currently just the placeholder for the MQTT link). Call once from app_run(). */
void communication_task_start(void);
