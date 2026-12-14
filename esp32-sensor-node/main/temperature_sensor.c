#include "temperature_sensor.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i2c_driver.h"
#include "perf.h"
#include "sensor_state.h"
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>

/* GPIO8/GPIO9: earmarked for I2C back when the fan's PWM/tach pins were
   chosen (see cooling_fan.c/fan_tach.c) -- ordinary GPIOs, no boot-strapping
   or SPI-flash role on the ESP32-S3. Wire SDA to GPIO8, SCL to GPIO9. */
#define TEMPERATURE_SENSOR_SDA_GPIO 8
#define TEMPERATURE_SENSOR_SCL_GPIO 9
#define TEMPERATURE_SENSOR_I2C_FREQ_HZ 100000

/* This breakout only exposes VCC/GND/SCL/SDA -- SDO (which normally selects
   the I2C address) is fixed on the board and the vendor doesn't document
   which level. Probe both documented addresses at startup and use whichever
   one actually answers with a recognized chip ID, rather than guessing. */
#define BME280_I2C_ADDR_SDO_LOW 0x76
#define BME280_I2C_ADDR_SDO_HIGH 0x77

/* BME280 and BMP280 are pin-compatible and share the same base register map
   (chip ID, reset, ctrl_meas, status, temperature/pressure data and trim
   registers) -- board vendors commonly sell the identical breakout PCB with
   either chip populated, silkscreened "BME/BMP280", so which one is present
   can only be determined at runtime via the chip ID register. BMP280 adds
   no humidity sensor: no ctrl_hum register, no humidity trim/data
   registers. */
#define BME280_CHIP_ID 0x60
#define BMP280_CHIP_ID 0x58

#define BME280_REG_CALIB_T 0x88     /* 6 bytes: dig_T1..dig_T3 */
#define BME280_REG_CALIB_H1 0xA1    /* 1 byte: dig_H1 */
#define BME280_REG_CALIB_H2_H6 0xE1 /* 7 bytes: dig_H2..dig_H6 */
#define BME280_REG_CHIP_ID 0xD0
#define BME280_REG_RESET 0xE0
#define BME280_REG_CTRL_HUM 0xF2
#define BME280_REG_STATUS 0xF3
#define BME280_REG_CTRL_MEAS 0xF4
#define BME280_REG_PRESS_MSB 0xF7 /* first of an 8-byte burst: press(3) temp(3) hum(2) */

#define BME280_RESET_CMD 0xB6
#define BME280_STATUS_MEASURING_BIT 0x08
#define BME280_MEASURING_POLL_ATTEMPTS 10
/* Must be a real tick, not just a real millisecond count: with the default
   CONFIG_FREERTOS_HZ=100 (10ms/tick), pdMS_TO_TICKS() truncates anything
   under 10 down to 0 ticks, and vTaskDelay(0) doesn't actually sleep -- it
   just yields. A 5ms value here silently turned this into a near-zero-delay
   busy-poll loop that finished all 10 attempts in ~1-2ms, well under the
   ~5.5-6.4ms (typ/max) conversion time at osrs_t=x1/osrs_p=x1, so every
   poll genuinely timed out except when incidental boot-time logging
   overhead happened to buy enough real delay by accident. */
#define BME280_MEASURING_POLL_DELAY_MS 10

/* osrs_h=x1 (ctrl_hum bits [2:0]) */
#define BME280_CTRL_HUM_OSRS_H_X1 0x01
/* osrs_t=x1 [7:5], osrs_p=x1 [4:2], mode=forced [1:0] */
#define BME280_CTRL_MEAS_FORCED_X1 0x25

static const char *TAG = "temperature_sensor";
static i2c_driver_t *s_dev;
static perf_stats_t s_read_stats = {.name = "i2c_burst_read"};
static bool s_has_humidity; /* true only if the chip found is a BME280, not a BMP280 */

/* Bosch calibration ("trim") values, read once at init and used by the
   compensation formulas below -- see the BME280 datasheet section 4.2.3.
   Pressure trim values live in the same register block but aren't read:
   sensor_state has no pressure field, so there's nothing to compensate. */
static struct {
    uint16_t dig_T1;
    int16_t dig_T2, dig_T3;
    uint8_t dig_H1;
    int16_t dig_H2;
    uint8_t dig_H3;
    int16_t dig_H4, dig_H5;
    int8_t dig_H6;
} s_calib;

static int32_t s_t_fine; /* carries fine temperature into the humidity formula, per datasheet */

static bool probe_chip_id(uint8_t addr, i2c_driver_t **out_dev, uint8_t *out_chip_id)
{
    i2c_driver_config_t config = {
        .sda_gpio = TEMPERATURE_SENSOR_SDA_GPIO,
        .scl_gpio = TEMPERATURE_SENSOR_SCL_GPIO,
        .freq_hz = TEMPERATURE_SENSOR_I2C_FREQ_HZ,
        .device_addr = addr,
    };
    i2c_driver_t *dev;
    if (i2c_driver_init(&config, &dev) != ESP_OK) {
        return false;
    }

    uint8_t chip_id = 0;
    esp_err_t err = i2c_driver_read_reg(dev, BME280_REG_CHIP_ID, &chip_id, 1);
    if (err != ESP_OK) {
        return false;
    }
    if (chip_id != BME280_CHIP_ID && chip_id != BMP280_CHIP_ID) {
        ESP_LOGW(TAG, "Device at 0x%02X answered but chip ID was 0x%02X, expected 0x%02X (BME280) or 0x%02X (BMP280)",
                 addr, chip_id, BME280_CHIP_ID, BMP280_CHIP_ID);
        return false;
    }

    ESP_LOGI(TAG, "%s found at address 0x%02X", chip_id == BME280_CHIP_ID ? "BME280" : "BMP280", addr);
    *out_dev = dev;
    *out_chip_id = chip_id;
    return true;
}

static void read_calibration(void)
{
    uint8_t t[6];
    ESP_ERROR_CHECK(i2c_driver_read_reg(s_dev, BME280_REG_CALIB_T, t, sizeof(t)));
    s_calib.dig_T1 = (uint16_t)(t[1] << 8 | t[0]);
    s_calib.dig_T2 = (int16_t)(t[3] << 8 | t[2]);
    s_calib.dig_T3 = (int16_t)(t[5] << 8 | t[4]);

    if (!s_has_humidity) {
        return; /* BMP280 has no humidity trim registers to read */
    }

    uint8_t h1;
    ESP_ERROR_CHECK(i2c_driver_read_reg(s_dev, BME280_REG_CALIB_H1, &h1, 1));
    s_calib.dig_H1 = h1;

    uint8_t h[7];
    ESP_ERROR_CHECK(i2c_driver_read_reg(s_dev, BME280_REG_CALIB_H2_H6, h, sizeof(h)));
    s_calib.dig_H2 = (int16_t)(h[1] << 8 | h[0]);
    s_calib.dig_H3 = h[2];
    s_calib.dig_H4 = (int16_t)(((int8_t)h[3]) * 16) + (h[4] & 0x0F);
    s_calib.dig_H5 = (int16_t)(((int8_t)h[5]) * 16) + (h[4] >> 4);
    s_calib.dig_H6 = (int8_t)h[6];
}

/* Bosch's official double-precision compensation formulas (datasheet
   section 4.2.3 / Appendix A), transcribed directly rather than
   reimplemented from scratch -- these are load-bearing fixed-point-derived
   formulas, not something to approximate. compensate_temperature() must run
   before compensate_humidity() each cycle: it sets s_t_fine, which the
   humidity formula depends on. */
static double compensate_temperature(int32_t adc_T)
{
    double var1 = (((double)adc_T) / 16384.0 - ((double)s_calib.dig_T1) / 1024.0) * ((double)s_calib.dig_T2);
    double var2 = ((((double)adc_T) / 131072.0 - ((double)s_calib.dig_T1) / 8192.0) *
                   (((double)adc_T) / 131072.0 - ((double)s_calib.dig_T1) / 8192.0)) * ((double)s_calib.dig_T3);
    s_t_fine = (int32_t)(var1 + var2);
    return (var1 + var2) / 5120.0;
}

static double compensate_humidity(int32_t adc_H)
{
    double var_h = ((double)s_t_fine) - 76800.0;
    var_h = (adc_H - (((double)s_calib.dig_H4) * 64.0 + ((double)s_calib.dig_H5) / 16384.0 * var_h)) *
            (((double)s_calib.dig_H2) / 65536.0 * (1.0 + ((double)s_calib.dig_H6) / 67108864.0 * var_h *
            (1.0 + ((double)s_calib.dig_H3) / 67108864.0 * var_h)));
    var_h = var_h * (1.0 - ((double)s_calib.dig_H1) * var_h / 524288.0);
    if (var_h > 100.0) {
        var_h = 100.0;
    } else if (var_h < 0.0) {
        var_h = 0.0;
    }
    return var_h;
}

static esp_err_t wait_for_measurement(void)
{
    for (int i = 0; i < BME280_MEASURING_POLL_ATTEMPTS; i++) {
        uint8_t status = 0;
        esp_err_t err = i2c_driver_read_reg(s_dev, BME280_REG_STATUS, &status, 1);
        if (err != ESP_OK) {
            return err;
        }
        if ((status & BME280_STATUS_MEASURING_BIT) == 0) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(BME280_MEASURING_POLL_DELAY_MS));
    }
    return ESP_ERR_TIMEOUT;
}

void temperature_sensor_init(void)
{
    uint8_t chip_id = 0;
    if (!probe_chip_id(BME280_I2C_ADDR_SDO_LOW, &s_dev, &chip_id) &&
        !probe_chip_id(BME280_I2C_ADDR_SDO_HIGH, &s_dev, &chip_id)) {
        ESP_LOGE(TAG, "No BME280/BMP280 found at 0x%02X or 0x%02X -- check wiring",
                 BME280_I2C_ADDR_SDO_LOW, BME280_I2C_ADDR_SDO_HIGH);
        return;
    }
    s_has_humidity = (chip_id == BME280_CHIP_ID);

    ESP_ERROR_CHECK(i2c_driver_write_reg(s_dev, BME280_REG_RESET, BME280_RESET_CMD));
    vTaskDelay(pdMS_TO_TICKS(10)); /* datasheet: allow the power-on-reset sequence to complete */

    read_calibration();

    /* ctrl_hum only takes effect after the next ctrl_meas write (datasheet
       section 5.4.3), so this must happen once here, before any
       temperature_sensor_handler() call writes ctrl_meas. BMP280 has no
       ctrl_hum register at all, so this is skipped entirely for it. */
    if (s_has_humidity) {
        ESP_ERROR_CHECK(i2c_driver_write_reg(s_dev, BME280_REG_CTRL_HUM, BME280_CTRL_HUM_OSRS_H_X1));
    }

    ESP_LOGI(TAG, "%s configured (osrs_t=x1, osrs_p=x1%s, forced mode)",
             s_has_humidity ? "BME280" : "BMP280", s_has_humidity ? ", osrs_h=x1" : "");
}

void temperature_sensor_handler(void)
{
    if (s_dev == NULL) {
        return; /* init couldn't find the sensor; nothing to do */
    }

    /* Forced mode: one conversion per call, then the sensor sleeps itself --
       matches this handler's 1Hz cadence naturally, no normal-mode standby
       timing to configure. */
    esp_err_t err = i2c_driver_write_reg(s_dev, BME280_REG_CTRL_MEAS, BME280_CTRL_MEAS_FORCED_X1);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to trigger measurement: %s", esp_err_to_name(err));
        return;
    }

    err = wait_for_measurement();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Timed out waiting for measurement: %s", esp_err_to_name(err));
        return;
    }

    uint8_t raw[8];
    /* BMP280 has no humidity data registers past 0xFC -- only read the
       pressure+temperature bytes that actually exist for it. */
    size_t burst_len = s_has_humidity ? sizeof(raw) : 6;
    perf_timer_t read_timer;
    perf_timer_start(&read_timer);
    err = i2c_driver_read_reg(s_dev, BME280_REG_PRESS_MSB, raw, burst_len);
    perf_sample_t read_sample = perf_timer_stop(&read_timer);
    ESP_LOGI(TAG, "I2C burst read took %lld us, %" PRIu32 " cycles%s", read_sample.us, read_sample.cycles,
             read_sample.cycles_valid ? "" : " (core changed)");
    perf_stats_add(&s_read_stats, &read_sample);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read measurement burst: %s", esp_err_to_name(err));
        return;
    }

    int32_t adc_T = ((int32_t)raw[3] << 12) | ((int32_t)raw[4] << 4) | ((int32_t)raw[5] >> 4);
    double temperature_c = compensate_temperature(adc_T); /* must run first: sets s_t_fine */

    float humidity_percent = NAN; /* this chip has no humidity sensor */
    if (s_has_humidity) {
        int32_t adc_H = ((int32_t)raw[6] << 8) | (int32_t)raw[7];
        humidity_percent = (float)compensate_humidity(adc_H);
    }

    sensor_reading_t reading = {
        .temperature_c = (float)temperature_c,
        .humidity_percent = humidity_percent,
    };
    sensor_state_set(&reading);

    if (s_has_humidity) {
        ESP_LOGI(TAG, "Temperature: %.2f C, Humidity: %.2f %%", reading.temperature_c, reading.humidity_percent);
    } else {
        ESP_LOGI(TAG, "Temperature: %.2f C (no humidity sensor on this chip)", reading.temperature_c);
    }
}
