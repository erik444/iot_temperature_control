#pragma once

/* Creates the output FreeRTOS task, which owns every actuator component
   (status LED, cooling fan). Call once from app_run(). */
void output_task_start(void);
