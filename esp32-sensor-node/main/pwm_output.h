#pragma once

#include "esp_err.h"
#include <stdint.h>

/* Generic, reusable PWM output driver built on the LEDC peripheral. Knows
   nothing about fans, sensors, or any other component — just drives a duty
   cycle on a GPIO. Handle-based so multiple independent PWM outputs can
   coexist (e.g. a second fan, an LED dimmer) without touching this file. */

typedef struct pwm_output pwm_output_t;

typedef struct {
    int gpio_num;
    uint32_t freq_hz; /* e.g. 25000 for standard PC-fan PWM (Intel spec) */
} pwm_output_config_t;

/* Claims the next free LEDC timer + channel and configures the GPIO for PWM
   output at 0%. Returns ESP_ERR_NO_MEM if every timer/channel is already in
   use by a previous pwm_output_init() call. */
esp_err_t pwm_output_init(const pwm_output_config_t *config, pwm_output_t **out_handle);

/* Sets the duty cycle. Returns ESP_ERR_INVALID_ARG if percent is outside
   [0, 100] rather than silently clamping — callers that want forgiving
   behavior should clamp before calling. */
esp_err_t pwm_output_set_percent(pwm_output_t *handle, float percent);

/* Reads the duty cycle back from the actual hardware duty register (not a
   cached value) and converts it to a percentage. */
esp_err_t pwm_output_get_percent(pwm_output_t *handle, float *out_percent);
