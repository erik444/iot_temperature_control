#include "cooling_fan.h"

#include "esp_log.h"
#include "fan_control_state.h"
#include "pwm_output.h"

/* GPIO4: an ordinary general-purpose pin on the ESP32-S3-DevKitC-1 with no
   boot-strapping role and no internal SPI-flash/PSRAM function, unlike many
   other pins on this chip. Change here if the physical wiring changes. */
#define COOLING_FAN_GPIO 4
#define COOLING_FAN_PWM_FREQ_HZ 25000 /* standard PC-fan PWM frequency (Intel spec) */

/* Resting speed used until fan_control_state has a value at all -- many PC
   fans don't spin up reliably from a dead stop at very low duty anyway, and
   a bit of constant airflow is normally fine as a startup default. */
#define FAN_PERCENT_IDLE 20.0f

static const char *TAG = "cooling_fan";
static pwm_output_t *s_pwm = NULL;

void cooling_fan_init(void)
{
    pwm_output_config_t config = {
        .gpio_num = COOLING_FAN_GPIO,
        .freq_hz = COOLING_FAN_PWM_FREQ_HZ,
    };
    ESP_ERROR_CHECK(pwm_output_init(&config, &s_pwm));
    ESP_ERROR_CHECK(pwm_output_set_percent(s_pwm, FAN_PERCENT_IDLE));

    ESP_LOGI(TAG, "Cooling fan configured on GPIO%d at %dHz, idle at %.0f%%",
             COOLING_FAN_GPIO, COOLING_FAN_PWM_FREQ_HZ, FAN_PERCENT_IDLE);
}

void cooling_fan_handler(void)
{
    /* This component only knows how to drive a target percent -- it doesn't
       know or care whether that number came from a manual dial (speed_dial
       today) or, later, temperature-derived logic. Whichever component last
       called fan_control_state_set() decides. */
    float target_percent = FAN_PERCENT_IDLE;
    fan_control_state_get(&target_percent);

    esp_err_t err = pwm_output_set_percent(s_pwm, target_percent);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to set fan PWM duty: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "PWM set to %.0f%%", target_percent);
}
