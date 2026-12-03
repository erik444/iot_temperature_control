#include "i2c_driver.h"

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define I2C_DRIVER_MAX_DEVICES 4
#define I2C_DRIVER_TIMEOUT_MS 1000

static const char *TAG = "i2c_driver";

struct i2c_driver {
    i2c_master_dev_handle_t dev;
};

/* Simple static allocator, same pattern as pwm_output.c: each init() call
   claims the next free slot. No free/deinit path yet -- fine for a
   fixed-at-startup instance count. */
static struct i2c_driver s_instances[I2C_DRIVER_MAX_DEVICES];
static int s_instance_count = 0;

static i2c_master_bus_handle_t s_bus;
static SemaphoreHandle_t s_bus_mutex;

esp_err_t i2c_driver_init(const i2c_driver_config_t *config, i2c_driver_t **out_handle)
{
    if (config == NULL || out_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_instance_count >= I2C_DRIVER_MAX_DEVICES) {
        ESP_LOGE(TAG, "No free device slots left (%d already allocated)", s_instance_count);
        return ESP_ERR_NO_MEM;
    }

    if (s_bus == NULL) {
        i2c_master_bus_config_t bus_config = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = config->sda_gpio,
            .scl_io_num = config->scl_gpio,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        esp_err_t err = i2c_new_master_bus(&bus_config, &s_bus);
        if (err != ESP_OK) {
            return err;
        }
        s_bus_mutex = xSemaphoreCreateMutex();
        ESP_LOGI(TAG, "I2C bus initialized (SDA=GPIO%d, SCL=GPIO%d)", config->sda_gpio, config->scl_gpio);
    }

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = config->device_addr,
        .scl_speed_hz = config->freq_hz,
    };
    i2c_master_dev_handle_t dev;
    esp_err_t err = i2c_master_bus_add_device(s_bus, &dev_config, &dev);
    if (err != ESP_OK) {
        return err;
    }

    struct i2c_driver *instance = &s_instances[s_instance_count++];
    instance->dev = dev;

    ESP_LOGI(TAG, "Attached I2C device at 0x%02X", config->device_addr);
    *out_handle = instance;
    return ESP_OK;
}

esp_err_t i2c_driver_read_reg(i2c_driver_t *handle, uint8_t reg_addr, uint8_t *data, size_t len)
{
    if (handle == NULL || data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_bus_mutex, pdMS_TO_TICKS(I2C_DRIVER_TIMEOUT_MS)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = i2c_master_transmit_receive(handle->dev, &reg_addr, 1, data, len,
                                                 pdMS_TO_TICKS(I2C_DRIVER_TIMEOUT_MS));
    xSemaphoreGive(s_bus_mutex);
    return err;
}

esp_err_t i2c_driver_write_reg(i2c_driver_t *handle, uint8_t reg_addr, uint8_t data)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t write_buf[2] = {reg_addr, data};
    if (xSemaphoreTake(s_bus_mutex, pdMS_TO_TICKS(I2C_DRIVER_TIMEOUT_MS)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = i2c_master_transmit(handle->dev, write_buf, sizeof(write_buf),
                                         pdMS_TO_TICKS(I2C_DRIVER_TIMEOUT_MS));
    xSemaphoreGive(s_bus_mutex);
    return err;
}
