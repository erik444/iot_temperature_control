#include "speed_dial.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "fan_control_state.h"

/* GPIO1 = ADC1 channel 0 on the ESP32-S3 (confirmed against
   soc/esp32s3/include/soc/adc_channel.h). ADC1 (not ADC2) specifically
   because ADC2 shares hardware with the WiFi driver and gives unreliable
   readings while WiFi is active -- this project uses WiFi for MQTT. */
#define SPEED_DIAL_ADC_UNIT ADC_UNIT_1
#define SPEED_DIAL_ADC_CHANNEL ADC_CHANNEL_0
#define SPEED_DIAL_ADC_ATTEN ADC_ATTEN_DB_12 /* full 0-3.3V input range */
#define SPEED_DIAL_ADC_MAX_RAW 4095.0f /* ADC_BITWIDTH_DEFAULT is 12-bit on the S3 */

static const char *TAG = "speed_dial";
static adc_oneshot_unit_handle_t s_adc_handle;
static adc_cali_handle_t s_cali_handle = NULL;
static bool s_calibrated = false;

void speed_dial_init(void)
{
    adc_oneshot_unit_init_cfg_t unit_config = {
        .unit_id = SPEED_DIAL_ADC_UNIT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_config, &s_adc_handle));

    adc_oneshot_chan_cfg_t chan_config = {
        .atten = SPEED_DIAL_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_handle, SPEED_DIAL_ADC_CHANNEL, &chan_config));

    /* Calibration converts the raw ADC count into an actual millivolt value
       (accounting for this chip's eFuse-stored reference-voltage curve)
       instead of just assuming a linear 0-3.3V mapping. Falls back to
       reporting raw-only if this specific chip wasn't calibrated at the
       factory (do_calibration stays false; handler logs raw counts instead
       of volts in that case). */
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = SPEED_DIAL_ADC_UNIT,
        .chan = SPEED_DIAL_ADC_CHANNEL,
        .atten = SPEED_DIAL_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_calibrated = (adc_cali_create_scheme_curve_fitting(&cali_config, &s_cali_handle) == ESP_OK);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cali_config = {
        .unit_id = SPEED_DIAL_ADC_UNIT,
        .atten = SPEED_DIAL_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_calibrated = (adc_cali_create_scheme_line_fitting(&cali_config, &s_cali_handle) == ESP_OK);
#endif
    if (!s_calibrated) {
        ESP_LOGW(TAG, "ADC calibration unavailable on this chip -- will log raw counts instead of volts");
    }

    ESP_LOGI(TAG, "Speed dial configured on ADC1 channel %d (GPIO1)", SPEED_DIAL_ADC_CHANNEL);
}

void speed_dial_handler(void)
{
    int raw = 0;
    esp_err_t err = adc_oneshot_read(s_adc_handle, SPEED_DIAL_ADC_CHANNEL, &raw);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read speed dial: %s", esp_err_to_name(err));
        return;
    }

    float percent = (float)raw / SPEED_DIAL_ADC_MAX_RAW * 100.0f;
    if (percent < 0.0f) {
        percent = 0.0f;
    } else if (percent > 100.0f) {
        percent = 100.0f;
    }

    fan_control_state_set(percent);

    if (s_calibrated) {
        int millivolts = 0;
        if (adc_cali_raw_to_voltage(s_cali_handle, raw, &millivolts) == ESP_OK) {
            ESP_LOGI(TAG, "Dial: %.2fV -> %.0f%%", millivolts / 1000.0f, percent);
            return;
        }
    }
    ESP_LOGI(TAG, "Dial: raw=%d -> %.0f%%", raw, percent);
}
