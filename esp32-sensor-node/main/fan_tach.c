#include "fan_tach.h"

#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"
#include "fan_tach_state.h"

/* GPIO5: paired with GPIO4 (cooling_fan's PWM pin) when that pin was chosen --
   an ordinary general-purpose pin, no boot-strapping or SPI-flash role. */
#define FAN_TACH_GPIO 5

/* Fan tach is open-drain and pulses low twice per revolution (standard PC
   fan convention). The counter is cleared every ~1s cycle in the handler, so
   10000 is a large safety margin over the realistic ceiling (this fan's
   spec is 1550 RPM max => ~52 pulses/sec). */
#define FAN_TACH_PCNT_HIGH_LIMIT 10000
#define FAN_TACH_PCNT_LOW_LIMIT (-1)
#define FAN_TACH_GLITCH_FILTER_NS 1000 /* rejects noise near the nearby 25kHz PWM line */
#define FAN_TACH_PULSES_PER_REV 2

static const char *TAG = "fan_tach";
static pcnt_unit_handle_t s_pcnt_unit;

void fan_tach_init(void)
{
    pcnt_unit_config_t unit_config = {
        .low_limit = FAN_TACH_PCNT_LOW_LIMIT,
        .high_limit = FAN_TACH_PCNT_HIGH_LIMIT,
    };
    ESP_ERROR_CHECK(pcnt_new_unit(&unit_config, &s_pcnt_unit));

    pcnt_glitch_filter_config_t filter_config = {
        .max_glitch_ns = FAN_TACH_GLITCH_FILTER_NS,
    };
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(s_pcnt_unit, &filter_config));

    pcnt_chan_config_t chan_config = {
        .edge_gpio_num = FAN_TACH_GPIO,
        .level_gpio_num = -1,
    };
    pcnt_channel_handle_t chan;
    ESP_ERROR_CHECK(pcnt_new_channel(s_pcnt_unit, &chan_config, &chan));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(chan, PCNT_CHANNEL_EDGE_ACTION_HOLD, PCNT_CHANNEL_EDGE_ACTION_INCREASE));

    /* Defensive second layer alongside the external 10k pull-up in the
       physical wiring -- the tach line is open-drain and needs a pull-up to
       read a clean idle-high level. */
    ESP_ERROR_CHECK(gpio_pullup_en(FAN_TACH_GPIO));

    ESP_ERROR_CHECK(pcnt_unit_enable(s_pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(s_pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_start(s_pcnt_unit));

    ESP_LOGI(TAG, "Fan tach configured on GPIO%d (PCNT)", FAN_TACH_GPIO);
}

void fan_tach_handler(void)
{
    int count = 0;
    esp_err_t err = pcnt_unit_get_count(s_pcnt_unit, &count);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read fan tach count: %s", esp_err_to_name(err));
        return;
    }
    ESP_ERROR_CHECK(pcnt_unit_clear_count(s_pcnt_unit));

    /* One-second handler cadence (see sensor_task.c) means no extra
       time-scaling is needed here: count is already "pulses per second". */
    float rpm = (float)count / FAN_TACH_PULSES_PER_REV * 60.0f;

    fan_tach_state_set(rpm);
    ESP_LOGI(TAG, "Fan RPM: %.0f", rpm);
}
