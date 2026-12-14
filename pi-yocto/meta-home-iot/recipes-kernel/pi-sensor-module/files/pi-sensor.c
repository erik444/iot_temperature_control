// SPDX-License-Identifier: GPL-2.0-only
/*
 * pi-sensor: character-device driver for Pi2's onboard BMP280/BME280,
 * matching the ESP32 side's temperature_sensor.c register map and the
 * project's "probe both chip IDs, don't assume which part is wired"
 * approach. Reports temperature only (no pressure/humidity path), since
 * that is the only field this project's shared state model carries on
 * the ESP32 side too.
 *
 * Exposes a single /dev/pi-sensor node (misc device, dynamic minor).
 * Read returns the latest temperature as ASCII "<whole>.<hundredths>\n",
 * e.g. "22.87\n", triggering one fresh forced-mode conversion per read.
 */

#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/mutex.h>

#define PI_SENSOR_REG_CHIP_ID   0xD0
#define PI_SENSOR_REG_CTRL_MEAS 0xF4
#define PI_SENSOR_REG_STATUS    0xF3
#define PI_SENSOR_REG_CALIB_T1  0x88
#define PI_SENSOR_REG_TEMP_MSB  0xFA

#define PI_SENSOR_CHIP_ID_BMP280 0x58
#define PI_SENSOR_CHIP_ID_BME280 0x60

/* osrs_t = 001 (x1), osrs_p = 000 (skip pressure), mode = 01 (forced) */
#define PI_SENSOR_CTRL_MEAS_FORCED_T1X 0x21
#define PI_SENSOR_STATUS_MEASURING_BIT 0x08
#define PI_SENSOR_MEASURE_POLL_RETRIES 20
/* Wait between two status polls. A x1 temperature conversion takes at most
 * 6.4 ms (BMP280 datasheet). msleep(10) slept 12-16.6 ms on this kernel,
 * because msleep rounds up to timer ticks (Phase 6 ftrace measurement).
 * usleep_range() uses a high-resolution timer. */
#define PI_SENSOR_MEASURE_POLL_DELAY_MIN_US 7000
#define PI_SENSOR_MEASURE_POLL_DELAY_MAX_US 8000

struct pi_sensor_data {
	struct i2c_client *client;
	struct miscdevice miscdev;
	struct mutex lock;

	u16 dig_t1;
	s16 dig_t2;
	s16 dig_t3;
	s32 t_fine;
};

/* Only one Pi2 sensor exists in this project -- same single-static-instance
 * style already used for sensor_state.c/fan_control_state.c on the ESP32
 * side, rather than building multi-instance plumbing nothing here needs.
 */
static struct pi_sensor_data *g_pi_sensor;

static int pi_sensor_read_calibration(struct pi_sensor_data *data)
{
	struct i2c_client *client = data->client;
	u8 buf[6];
	int ret;
	int i;

	for (i = 0; i < 6; i++) {
		ret = i2c_smbus_read_byte_data(client, PI_SENSOR_REG_CALIB_T1 + i);
		if (ret < 0)
			return ret;
		buf[i] = (u8)ret;
	}

	data->dig_t1 = (u16)(buf[0] | (buf[1] << 8));
	data->dig_t2 = (s16)(buf[2] | (buf[3] << 8));
	data->dig_t3 = (s16)(buf[4] | (buf[5] << 8));
	return 0;
}

/* Bosch's official 32-bit integer compensation formula (BMP280/BME280
 * datasheet, compensate_T_int32) -- transcribed directly from the
 * datasheet, same source already used for the ESP32 side's double-
 * precision version. Integer, not floating point: kernel code avoids the
 * FPU. Returns temperature in units of 0.01 degC and caches t_fine for
 * (a future) pressure compensation, matching the datasheet's own flow,
 * even though this driver never uses t_fine for pressure here.
 */
static s32 pi_sensor_compensate_temperature(struct pi_sensor_data *data, s32 adc_t)
{
	s32 var1, var2, temperature;

	var1 = ((((adc_t >> 3) - ((s32)data->dig_t1 << 1))) * ((s32)data->dig_t2)) >> 11;
	var2 = (((((adc_t >> 4) - ((s32)data->dig_t1)) *
		  ((adc_t >> 4) - ((s32)data->dig_t1))) >> 12) *
		((s32)data->dig_t3)) >> 14;

	data->t_fine = var1 + var2;
	temperature = (data->t_fine * 5 + 128) >> 8;
	return temperature;
}

/* Triggers one forced-mode conversion and returns temperature in 0.01 degC
 * units. Caller must hold data->lock.
 */
static int pi_sensor_measure(struct pi_sensor_data *data, s32 *out_temp_centidegc)
{
	struct i2c_client *client = data->client;
	u8 buf[3];
	s32 adc_t;
	int ret;
	int retry;

	ret = i2c_smbus_write_byte_data(client, PI_SENSOR_REG_CTRL_MEAS,
					 PI_SENSOR_CTRL_MEAS_FORCED_T1X);
	if (ret < 0)
		return ret;

	for (retry = 0; retry < PI_SENSOR_MEASURE_POLL_RETRIES; retry++) {
		ret = i2c_smbus_read_byte_data(client, PI_SENSOR_REG_STATUS);
		if (ret < 0)
			return ret;
		if (!(ret & PI_SENSOR_STATUS_MEASURING_BIT))
			break;
		usleep_range(PI_SENSOR_MEASURE_POLL_DELAY_MIN_US,
			     PI_SENSOR_MEASURE_POLL_DELAY_MAX_US);
	}
	if (retry == PI_SENSOR_MEASURE_POLL_RETRIES)
		return -ETIMEDOUT;

	ret = i2c_smbus_read_i2c_block_data(client, PI_SENSOR_REG_TEMP_MSB, 3, buf);
	if (ret != 3)
		return ret < 0 ? ret : -EIO;

	adc_t = ((s32)buf[0] << 12) | ((s32)buf[1] << 4) | (buf[2] >> 4);
	*out_temp_centidegc = pi_sensor_compensate_temperature(data, adc_t);
	return 0;
}

static ssize_t pi_sensor_read(struct file *file, char __user *user_buf,
			       size_t count, loff_t *ppos)
{
	struct pi_sensor_data *data = g_pi_sensor;
	char line[16];
	s32 temp_centidegc;
	int whole, frac;
	int len;
	int ret;

	/* Each fresh read (offset 0) takes a new reading; a second read()
	 * call against the same open/offset just re-serves the cached
	 * line -- matches the common /sys-style single-shot-attribute
	 * read pattern instead of re-measuring on every partial read.
	 */
	if (*ppos == 0) {
		mutex_lock(&data->lock);
		ret = pi_sensor_measure(data, &temp_centidegc);
		mutex_unlock(&data->lock);
		if (ret < 0)
			return ret;

		whole = temp_centidegc / 100;
		frac = temp_centidegc % 100;
		if (frac < 0)
			frac = -frac;
		len = scnprintf(line, sizeof(line), "%d.%02d\n", whole, frac);
	} else {
		len = 0;
	}

	return simple_read_from_buffer(user_buf, count, ppos, line, len);
}

static const struct file_operations pi_sensor_fops = {
	.owner = THIS_MODULE,
	.read = pi_sensor_read,
	.llseek = default_llseek,
};

static int pi_sensor_probe(struct i2c_client *client)
{
	struct pi_sensor_data *data;
	int chip_id;
	int ret;

	data = devm_kzalloc(&client->dev, sizeof(*data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	data->client = client;
	mutex_init(&data->lock);
	i2c_set_clientdata(client, data);

	chip_id = i2c_smbus_read_byte_data(client, PI_SENSOR_REG_CHIP_ID);
	if (chip_id < 0)
		return chip_id;

	if (chip_id != PI_SENSOR_CHIP_ID_BMP280 && chip_id != PI_SENSOR_CHIP_ID_BME280) {
		dev_err(&client->dev, "unexpected chip ID 0x%02x at 0x%02x\n",
			chip_id, client->addr);
		return -ENODEV;
	}
	dev_info(&client->dev, "found %s (chip ID 0x%02x) at 0x%02x\n",
		 chip_id == PI_SENSOR_CHIP_ID_BME280 ? "BME280" : "BMP280",
		 chip_id, client->addr);

	ret = pi_sensor_read_calibration(data);
	if (ret < 0)
		return ret;

	data->miscdev.minor = MISC_DYNAMIC_MINOR;
	data->miscdev.name = "pi-sensor";
	data->miscdev.fops = &pi_sensor_fops;
	ret = misc_register(&data->miscdev);
	if (ret < 0)
		return ret;

	g_pi_sensor = data;
	dev_info(&client->dev, "/dev/pi-sensor ready\n");
	return 0;
}

static void pi_sensor_remove(struct i2c_client *client)
{
	struct pi_sensor_data *data = i2c_get_clientdata(client);

	misc_deregister(&data->miscdev);
	g_pi_sensor = NULL;
}

static const struct of_device_id pi_sensor_of_match[] = {
	{ .compatible = "home-iot,pi-sensor" },
	{ }
};
MODULE_DEVICE_TABLE(of, pi_sensor_of_match);

static const struct i2c_device_id pi_sensor_id[] = {
	{ "pi-sensor", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, pi_sensor_id);

static struct i2c_driver pi_sensor_driver = {
	.driver = {
		.name = "pi_sensor",
		.of_match_table = pi_sensor_of_match,
	},
	.probe = pi_sensor_probe,
	.remove = pi_sensor_remove,
	.id_table = pi_sensor_id,
};
module_i2c_driver(pi_sensor_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("home-iot-yocto project");
MODULE_DESCRIPTION("Character-device driver for Pi2's onboard BMP280/BME280 sensor");
