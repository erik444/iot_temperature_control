file(GLOB SRCS "fan_tach.c" "fan_tach_state.c" "app.c" "sensor_task.c" "speed_dial.c" "fan_control_state.c" "cooling_fan.c" "i2c_driver.c" "temperature_sensor.c" "mqtt_link.c" "perf.c" "*.c")

idf_component_register(SRCS ${SRCS}
                       INCLUDE_DIRS ".")
