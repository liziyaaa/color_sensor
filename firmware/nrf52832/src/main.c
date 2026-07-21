#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include "color_service.h"
#include "status_led.h"
#include "tcs34725.h"

LOG_MODULE_REGISTER(dual_color, LOG_LEVEL_INF);

#define DEVICE_NAME CONFIG_BT_DEVICE_NAME
#define DEVICE_NAME_LEN (sizeof(DEVICE_NAME) - 1)

#define APP_BUTTON_NODE DT_ALIAS(app_button)
#define SENSOR1_INT_NODE DT_ALIAS(sensor1_int)
#define SENSOR2_INT_NODE DT_ALIAS(sensor2_int)

#if !DT_NODE_HAS_STATUS(APP_BUTTON_NODE, okay)
#error "app-button devicetree alias is required"
#endif

static const struct gpio_dt_spec button =
	GPIO_DT_SPEC_GET(APP_BUTTON_NODE, gpios);
static const struct gpio_dt_spec sensor1_int =
	GPIO_DT_SPEC_GET(SENSOR1_INT_NODE, gpios);
static const struct gpio_dt_spec sensor2_int =
	GPIO_DT_SPEC_GET(SENSOR2_INT_NODE, gpios);

static struct gpio_callback button_callback;
static atomic_t bluetooth_connected;
static atomic_t acquisition_busy;
static uint16_t sequence_number;

static const struct tcs34725_device sensor1 = {
	.i2c_bus = DEVICE_DT_GET(DT_NODELABEL(i2c0)),
	.address = TCS34725_I2C_ADDRESS,
	.name = "TCS34725 channel 1",
};

static const struct tcs34725_device sensor2 = {
	.i2c_bus = DEVICE_DT_GET(DT_NODELABEL(i2c1)),
	.address = TCS34725_I2C_ADDRESS,
	.name = "TCS34725 channel 2",
};

K_SEM_DEFINE(acquisition_request, 0, 1);

static void button_debounce_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(button_debounce_work, button_debounce_handler);

static void advertising_work_handler(struct k_work *work);
static K_WORK_DEFINE(advertising_work, advertising_work_handler);

static const struct bt_data advertising_data[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
	BT_DATA(BT_DATA_NAME_COMPLETE, DEVICE_NAME, DEVICE_NAME_LEN),
};

static const struct bt_data scan_response_data[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_COLOR_SERVICE_VAL),
};

static void restore_idle_led(void)
{
	if (atomic_get(&bluetooth_connected)) {
		status_led_set(APP_LED_CONNECTED);
	} else {
		status_led_set(APP_LED_ADVERTISING);
	}
}

static void advertising_work_handler(struct k_work *work)
{
	int err;

	ARG_UNUSED(work);

	err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_2,
			      advertising_data, ARRAY_SIZE(advertising_data),
			      scan_response_data, ARRAY_SIZE(scan_response_data));
	if (err) {
		LOG_ERR("Advertising start failed: %d", err);
		status_led_set(APP_LED_ERROR);
		return;
	}

	LOG_INF("Advertising as %s", DEVICE_NAME);
	status_led_set(APP_LED_ADVERTISING);
}

static void connected(struct bt_conn *conn, uint8_t err)
{
	ARG_UNUSED(conn);

	if (err) {
		LOG_ERR("BLE connection failed: 0x%02x", err);
		return;
	}

	atomic_set(&bluetooth_connected, 1);
	LOG_INF("BLE connected");
	status_led_set(APP_LED_CONNECTED);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);

	atomic_clear(&bluetooth_connected);
	color_service_disconnected();
	LOG_INF("BLE disconnected: 0x%02x", reason);
	status_led_set(APP_LED_ADVERTISING);
}

static void connection_recycled(void)
{
	/* Restart connectable advertising after the old connection is released. */
	(void)k_work_submit(&advertising_work);
}

BT_CONN_CB_DEFINE(connection_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = connection_recycled,
};

static void button_debounce_handler(struct k_work *work)
{
	int pressed;

	ARG_UNUSED(work);

	pressed = gpio_pin_get_dt(&button);
	if (pressed < 0) {
		LOG_ERR("Button read failed: %d", pressed);
		return;
	}

	if (pressed != 0 && atomic_get(&acquisition_busy) == 0) {
		k_sem_give(&acquisition_request);
	}
}

static void button_pressed(const struct device *port,
			   struct gpio_callback *callback, uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(callback);
	ARG_UNUSED(pins);

	(void)k_work_reschedule(&button_debounce_work, K_MSEC(30));
}

static int gpio_inputs_init(void)
{
	int err;

	if (!gpio_is_ready_dt(&button) || !gpio_is_ready_dt(&sensor1_int) ||
	    !gpio_is_ready_dt(&sensor2_int)) {
		return -ENODEV;
	}

	err = gpio_pin_configure_dt(&button, GPIO_INPUT);
	if (err) {
		return err;
	}

	err = gpio_pin_configure_dt(&sensor1_int, GPIO_INPUT);
	if (err) {
		return err;
	}

	err = gpio_pin_configure_dt(&sensor2_int, GPIO_INPUT);
	if (err) {
		return err;
	}

	gpio_init_callback(&button_callback, button_pressed, BIT(button.pin));
	err = gpio_add_callback(button.port, &button_callback);
	if (err) {
		return err;
	}

	return gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
}

static bool sample_saturated(const struct tcs34725_sample *sample)
{
	return sample->clear >= TCS34725_SATURATION_THRESHOLD ||
	       sample->red >= TCS34725_SATURATION_THRESHOLD ||
	       sample->green >= TCS34725_SATURATION_THRESHOLD ||
	       sample->blue >= TCS34725_SATURATION_THRESHOLD;
}

static void packet_put_sample(struct color_ble_packet *packet,
			      const struct tcs34725_sample *sample,
			      bool channel1)
{
	if (channel1) {
		packet->channel1_clear_le = sys_cpu_to_le16(sample->clear);
		packet->channel1_red_le = sys_cpu_to_le16(sample->red);
		packet->channel1_green_le = sys_cpu_to_le16(sample->green);
		packet->channel1_blue_le = sys_cpu_to_le16(sample->blue);
	} else {
		packet->channel2_clear_le = sys_cpu_to_le16(sample->clear);
		packet->channel2_red_le = sys_cpu_to_le16(sample->red);
		packet->channel2_green_le = sys_cpu_to_le16(sample->green);
		packet->channel2_blue_le = sys_cpu_to_le16(sample->blue);
	}
}

static void acquire_and_send(void)
{
	struct tcs34725_sample channel1 = { 0 };
	struct tcs34725_sample channel2 = { 0 };
	struct color_ble_packet packet = { 0 };
	bool channel1_started = false;
	bool channel2_started = false;
	bool saturated = false;
	int err1;
	int err2;
	int notify_err;

	status_led_set(APP_LED_SAMPLING);
	LOG_INF("Acquisition %u started", (uint16_t)(sequence_number + 1U));

	/* Re-initialize here as well so a temporarily missing FPC can recover. */
	err1 = tcs34725_init(&sensor1);
	err2 = tcs34725_init(&sensor2);

	if (err1 == 0) {
		err1 = tcs34725_start(&sensor1);
		channel1_started = err1 == 0;
	}
	if (err2 == 0) {
		err2 = tcs34725_start(&sensor2);
		channel2_started = err2 == 0;
	}

	if (channel1_started || channel2_started) {
		k_sleep(K_MSEC(TCS34725_INTEGRATION_TIME_MS));
	}

	if (channel1_started) {
		err1 = tcs34725_read(&sensor1, &channel1);
		(void)tcs34725_stop(&sensor1);
	}
	if (channel2_started) {
		err2 = tcs34725_read(&sensor2, &channel2);
		(void)tcs34725_stop(&sensor2);
	}

	packet.sequence_le = sys_cpu_to_le16(++sequence_number);

	if (err1 == 0) {
		packet.flags |= COLOR_FLAG_CHANNEL1_VALID;
		packet_put_sample(&packet, &channel1, true);
		if (sample_saturated(&channel1)) {
			packet.flags |= COLOR_FLAG_CHANNEL1_SATURATED;
			saturated = true;
		}
	}

	if (err2 == 0) {
		packet.flags |= COLOR_FLAG_CHANNEL2_VALID;
		packet_put_sample(&packet, &channel2, false);
		if (sample_saturated(&channel2)) {
			packet.flags |= COLOR_FLAG_CHANNEL2_SATURATED;
			saturated = true;
		}
	}

	if (atomic_get(&bluetooth_connected)) {
		packet.flags |= COLOR_FLAG_BLE_CONNECTED;
	}
	if (color_service_notifications_enabled()) {
		packet.flags |= COLOR_FLAG_NOTIFY_ENABLED;
	}

	if (err1 != 0 && err2 != 0) {
		packet.status = COLOR_STATUS_BOTH_CHANNELS_ERROR;
	} else if (err1 != 0) {
		packet.status = COLOR_STATUS_CHANNEL1_ERROR;
	} else if (err2 != 0) {
		packet.status = COLOR_STATUS_CHANNEL2_ERROR;
	} else if (saturated) {
		packet.status = COLOR_STATUS_SATURATED;
	} else if (!atomic_get(&bluetooth_connected) ||
		   !color_service_notifications_enabled()) {
		packet.status = COLOR_STATUS_BLE_NOT_READY;
	} else {
		packet.status = COLOR_STATUS_OK;
	}

	color_service_store(&packet);

	LOG_INF("CH1 C/R/G/B: %u/%u/%u/%u (err %d)", channel1.clear,
		channel1.red, channel1.green, channel1.blue, err1);
	LOG_INF("CH2 C/R/G/B: %u/%u/%u/%u (err %d)", channel2.clear,
		channel2.red, channel2.green, channel2.blue, err2);

	if (packet.status == COLOR_STATUS_BLE_NOT_READY) {
		LOG_WRN("Data stored, but BLE notification is not enabled");
		status_led_set(APP_LED_ERROR);
		return;
	}

	status_led_set(APP_LED_SENDING);
	notify_err = color_service_notify();
	k_sleep(K_MSEC(350));

	if (notify_err) {
		LOG_ERR("BLE notification failed: %d", notify_err);
		if (packet.status == COLOR_STATUS_OK) {
			packet.status = COLOR_STATUS_BLE_SEND_ERROR;
			color_service_store(&packet);
		}
		status_led_set(APP_LED_ERROR);
		return;
	}

	if (packet.status != COLOR_STATUS_OK) {
		LOG_ERR("Acquisition completed with status %u", packet.status);
		status_led_set(APP_LED_ERROR);
		return;
	}

	LOG_INF("Notification queued successfully");
	status_led_set(APP_LED_SUCCESS);
	k_sleep(K_MSEC(900));
	restore_idle_led();
}

int main(void)
{
	int sensor1_err;
	int sensor2_err;
	int err;

	err = status_led_init();
	if (err) {
		LOG_ERR("Status LED initialization failed: %d", err);
		return 0;
	}
	status_led_set(APP_LED_BOOT);

	err = gpio_inputs_init();
	if (err) {
		LOG_ERR("GPIO input initialization failed: %d", err);
		status_led_set(APP_LED_ERROR);
		return 0;
	}

	/* Probe both sensors now; acquisition retries the probe on every press. */
	sensor1_err = tcs34725_init(&sensor1);
	sensor2_err = tcs34725_init(&sensor2);
	if (sensor1_err != 0 || sensor2_err != 0) {
		LOG_WRN("One or both color sensors are not ready at boot");
	}

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth initialization failed: %d", err);
		status_led_set(APP_LED_ERROR);
		return 0;
	}

	LOG_INF("Bluetooth initialized");
	(void)k_work_submit(&advertising_work);

	for (;;) {
		k_sem_take(&acquisition_request, K_FOREVER);
		if (!atomic_cas(&acquisition_busy, 0, 1)) {
			continue;
		}

		acquire_and_send();
		atomic_clear(&acquisition_busy);
	}

	return 0;
}
