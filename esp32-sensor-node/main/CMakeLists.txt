file(GLOB SRCS "fan_tach.c" "fan_tach_state.c" "app.c" "sensor_task.c" "speed_dial.c" "fan_control_state.c" "cooling_fan.c" "i2c_driver.c" "temperature_sensor.c" "mqtt_link.c" "perf.c" "*.c")

# The TLS files for mqtt_link.c (Phase 4, mutual TLS). pki/make-certs.sh in
# the repository root makes them and copies them to ../certs/.
# git keeps ca.crt and esp32-sensor-node.crt. The private key is not in git:
# run pki/make-certs.sh before the first build of a fresh clone.
idf_component_register(SRCS ${SRCS}
                       INCLUDE_DIRS "."
                       EMBED_TXTFILES "../certs/ca.crt"
                                      "../certs/esp32-sensor-node.crt"
                                      "../certs/esp32-sensor-node.key")
