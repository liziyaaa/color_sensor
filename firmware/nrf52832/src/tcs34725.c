#include "tcs34725.h"

#include <errno.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(tcs34725, LOG_LEVEL_INF);

#define TCS_CMD_BIT 0x80U
#define TCS_CMD_AUTO_INCREMENT 0x20U

#define TCS_REG_ENABLE 0x00U
#define TCS_REG_ATIME 0x01U
#define TCS_REG_ID 0x12U
#define TCS_REG_STATUS 0x13U
#define TCS_REG_CDATAL 0x14U
#define TCS_REG_CONTROL 0x0FU

#define TCS_ENABLE_PON 0x01U
#define TCS_ENABLE_AEN 0x02U
#define TCS_STATUS_AVALID 0x01U

#define TCS_ATIME_153_6_MS 0xC0U
#define TCS_GAIN_4X 0x01U
#define TCS34725_EXPECTED_ID 0x44U

static int register_write(const struct tcs34725_device *sensor,
			  uint8_t reg, uint8_t value)
{
	uint8_t data[] = { TCS_CMD_BIT | reg, value };

	return i2c_write(sensor->i2c_bus, data, sizeof(data), sensor->address);
}

static int register_read(const struct tcs34725_device *sensor,
			 uint8_t reg, uint8_t *value)
{
	uint8_t command = TCS_CMD_BIT | reg;

	return i2c_write_read(sensor->i2c_bus, sensor->address,
			      &command, sizeof(command), value, sizeof(*value));
}

int tcs34725_init(const struct tcs34725_device *sensor)
{
	uint8_t id;
	int err;

	if (!device_is_ready(sensor->i2c_bus)) {
		LOG_ERR("%s I2C bus is not ready", sensor->name);
		return -ENODEV;
	}

	err = register_write(sensor, TCS_REG_ENABLE, TCS_ENABLE_PON);
	if (err) {
		LOG_ERR("%s power-on failed: %d", sensor->name, err);
		return err;
	}

	k_sleep(K_MSEC(3));

	err = register_read(sensor, TCS_REG_ID, &id);
	if (err) {
		LOG_ERR("%s ID read failed: %d", sensor->name, err);
		return err;
	}

	if (id != TCS34725_EXPECTED_ID) {
		LOG_ERR("%s unexpected chip ID 0x%02x", sensor->name, id);
		return -ENODEV;
	}

	err = register_write(sensor, TCS_REG_ATIME, TCS_ATIME_153_6_MS);
	if (err) {
		return err;
	}

	err = register_write(sensor, TCS_REG_CONTROL, TCS_GAIN_4X);
	if (err) {
		return err;
	}

	/* Leave the oscillator powered, but keep RGBC conversion stopped. */
	err = register_write(sensor, TCS_REG_ENABLE, TCS_ENABLE_PON);
	if (!err) {
		LOG_INF("%s ready (ID 0x%02x, 153.6 ms, 4x gain)",
			sensor->name, id);
	}

	return err;
}

int tcs34725_start(const struct tcs34725_device *sensor)
{
	return register_write(sensor, TCS_REG_ENABLE,
			      TCS_ENABLE_PON | TCS_ENABLE_AEN);
}

int tcs34725_read(const struct tcs34725_device *sensor,
			 struct tcs34725_sample *sample)
{
	uint8_t status;
	uint8_t command = TCS_CMD_BIT | TCS_CMD_AUTO_INCREMENT | TCS_REG_CDATAL;
	uint8_t raw[8];
	int err;

	err = register_read(sensor, TCS_REG_STATUS, &status);
	if (err) {
		return err;
	}

	if ((status & TCS_STATUS_AVALID) == 0U) {
		return -EAGAIN;
	}

	err = i2c_write_read(sensor->i2c_bus, sensor->address,
			     &command, sizeof(command), raw, sizeof(raw));
	if (err) {
		return err;
	}

	sample->clear = sys_get_le16(&raw[0]);
	sample->red = sys_get_le16(&raw[2]);
	sample->green = sys_get_le16(&raw[4]);
	sample->blue = sys_get_le16(&raw[6]);

	return 0;
}

int tcs34725_stop(const struct tcs34725_device *sensor)
{
	return register_write(sensor, TCS_REG_ENABLE, TCS_ENABLE_PON);
}
