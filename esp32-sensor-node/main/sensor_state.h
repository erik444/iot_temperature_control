#pragma once

#include <stdbool.h>

typedef struct {
    float temperature_c;
    float humidity_percent;
} sensor_reading_t;

/* Creates the mutex guarding the shared reading. Must be called once before
   sensor_state_set()/sensor_state_get() are used from any task. */
void sensor_state_init(void);

/* Called by the sensor task whenever a fresh reading is available. */
void sensor_state_set(const sensor_reading_t *reading);

/* Called by the output/communication tasks to read the latest value.
   Returns false if no reading has ever been set yet. */
bool sensor_state_get(sensor_reading_t *out_reading);
