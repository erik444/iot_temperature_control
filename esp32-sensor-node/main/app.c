#include "app.h"

#include "communication_task.h"
#include "cooling_fan.h"
#include "fan_control_state.h"
#include "fan_tach.h"
#include "fan_tach_state.h"
#include "mqtt_link.h"
#include "output_task.h"
#include "perf.h"
#include "sensor_state.h"
#include "sensor_task.h"
#include "speed_dial.h"
#include "status_led.h"
#include "temperature_sensor.h"

void app_run(void)
{
    /* One-time hardware/state init for every component. Each call here uses a
       fixed name per component slot (e.g. status_led_init), so swapping the
       physical part behind a slot never requires changing this file — only
       replacing that component's own .c/.h pair. */
    perf_log_reset_reason();
    sensor_state_init();
    fan_control_state_init();
    fan_tach_state_init();
    status_led_init();
    cooling_fan_init();
    speed_dial_init();
    fan_tach_init();
    temperature_sensor_init();
    mqtt_link_init();

    sensor_task_start();
    output_task_start();
    communication_task_start();
}
