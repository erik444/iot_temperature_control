#include "pwm_output.h"

#include "driver/ledc.h"
#include "esp_log.h"
#include <inttypes.h>

#define PWM_OUTPUT_DUTY_RESOLUTION LEDC_TIMER_10_BIT
#define PWM_OUTPUT_MAX_DUTY ((1u << 10) - 1) /* 1023, matches the 10-bit resolution above */

static const char *TAG = "pwm_output";

struct pwm_output {
    ledc_channel_t channel;
    ledc_timer_t timer;
};

/* Simple static allocator: each pwm_output_init() call claims the next free
   LEDC timer + channel. No free/deinit path yet -- fine for a fixed-at-startup
   instance count; revisit if this ever needs to support runtime teardown. */
static struct pwm_output s_instances[LEDC_CHANNEL_MAX];
static int s_instance_count = 0;

esp_err_t pwm_output_init(const pwm_output_config_t *config, pwm_output_t **out_handle)
{
    if (config == NULL || out_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_instance_count >= LEDC_TIMER_MAX || s_instance_count >= LEDC_CHANNEL_MAX) {
        ESP_LOGE(TAG, "No free LEDC timer/channel left (%d instances already allocated)", s_instance_count);
        return ESP_ERR_NO_MEM;
    }

    ledc_timer_t timer = (ledc_timer_t)s_instance_count;
    ledc_channel_t channel = (ledc_channel_t)s_instance_count;

    ledc_timer_config_t timer_config = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = PWM_OUTPUT_DUTY_RESOLUTION,
        .timer_num = timer,
        .freq_hz = config->freq_hz,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_config);
    if (err != ESP_OK) {
        return err;
    }

    ledc_channel_config_t channel_config = {
        .gpio_num = config->gpio_num,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = channel,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = timer,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&channel_config);
    if (err != ESP_OK) {
        return err;
    }

    struct pwm_output *instance = &s_instances[s_instance_count];
    instance->channel = channel;
    instance->timer = timer;
    s_instance_count++;

    ESP_LOGI(TAG, "Initialized PWM output on GPIO%d (timer %d, channel %d, %" PRIu32 "Hz)",
             config->gpio_num, (int)timer, (int)channel, config->freq_hz);

    *out_handle = instance;
    return ESP_OK;
}

esp_err_t pwm_output_set_percent(pwm_output_t *handle, float percent)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (percent < 0.0f || percent > 100.0f) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t duty = (uint32_t)(percent / 100.0f * PWM_OUTPUT_MAX_DUTY + 0.5f);

    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, handle->channel, duty);
    if (err != ESP_OK) {
        return err;
    }
    return ledc_update_duty(LEDC_LOW_SPEED_MODE, handle->channel);
}

esp_err_t pwm_output_get_percent(pwm_output_t *handle, float *out_percent)
{
    if (handle == NULL || out_percent == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t duty = ledc_get_duty(LEDC_LOW_SPEED_MODE, handle->channel);
    if (duty == LEDC_ERR_DUTY) {
        return ESP_FAIL;
    }

    *out_percent = (float)duty / (float)PWM_OUTPUT_MAX_DUTY * 100.0f;
    return ESP_OK;
}
