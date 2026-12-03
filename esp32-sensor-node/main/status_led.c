#include "status_led.h"

#include "esp_log.h"
#include "led_strip.h"
#include "sdkconfig.h"

/* Board's onboard addressable LED is a WS2812 on GPIO48 (confirmed empirically
   for this DevKitC-1 unit; see sdkconfig.defaults). */
#define STATUS_LED_GPIO CONFIG_BLINK_GPIO

static const char *TAG = "status_led";
static led_strip_handle_t s_led_strip;
static bool s_led_on = false;

void status_led_init(void)
{
    ESP_LOGI(TAG, "Configuring status LED (WS2812) on GPIO%d", STATUS_LED_GPIO);

    led_strip_config_t strip_config = {
        .strip_gpio_num = STATUS_LED_GPIO,
        .max_leds = 1,
    };
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000, // 10MHz
        .flags.with_dma = false,
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &s_led_strip));
    led_strip_clear(s_led_strip);
}

void status_led_handler(void)
{
    if (s_led_on) {
        led_strip_set_pixel(s_led_strip, 0, 10, 25, 35); // dim light blue
        led_strip_refresh(s_led_strip);
    } else {
        led_strip_clear(s_led_strip);
    }
    s_led_on = !s_led_on;
}
