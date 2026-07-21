#ifndef TCS34725_H_
#define TCS34725_H_

#include <stdint.h>
#include <zephyr/device.h>

#define TCS34725_I2C_ADDRESS 0x29
#define TCS34725_INTEGRATION_TIME_MS 160
#define TCS34725_SATURATION_THRESHOLD 65000U

struct tcs34725_device {
	const struct device *i2c_bus;
	uint8_t address;
	const char *name;
};

struct tcs34725_sample {
	uint16_t clear;
	uint16_t red;
	uint16_t green;
	uint16_t blue;
};

int tcs34725_init(const struct tcs34725_device *sensor);
int tcs34725_start(const struct tcs34725_device *sensor);
int tcs34725_read(const struct tcs34725_device *sensor,
			 struct tcs34725_sample *sample);
int tcs34725_stop(const struct tcs34725_device *sensor);

#endif /* TCS34725_H_ */
