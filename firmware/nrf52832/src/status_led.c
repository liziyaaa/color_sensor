#include "status_led.h"

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#define STATUS_LED_NODE DT_ALIAS(status_led)

#if !DT_NODE_HAS_STATUS(STATUS_LED_NODE, okay)
#error "status-led devicetree alias is required"
#endif

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(STATUS_LED_NODE, gpios);
static atomic_t current_state = ATOMIC_INIT(APP_LED_BOOT);
static atomic_t phase;

static void led_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(led_work, led_work_handler);

static void led_work_handler(struct k_work *work)
{
	enum app_led_state state = (enum app_led_state)atomic_get(&current_state);
	uint32_t step = (uint32_t)atomic_inc(&phase);
	bool on = false;
	uint32_t delay_ms = 100U;

	ARG_UNUSED(work);

	switch (state) {
	case APP_LED_BOOT:
		on = (step % 2U) == 0U;
		break;
	case APP_LED_ADVERTISING:
		/* One short flash every second. */
		on = (step % 10U) == 0U;
		break;
	case APP_LED_CONNECTED:
		on = true;
		delay_ms = 500U;
		break;
	case APP_LED_SAMPLING:
		/* Continuous fast blinking. */
		on = (step % 2U) == 0U;
		break;
	case APP_LED_SENDING:
		/* Two short flashes in a one-second frame. */
		on = (step % 10U) == 0U || (step % 10U) == 2U;
		break;
	case APP_LED_SUCCESS:
		/* Three short flashes. The application later restores idle state. */
		on = (step % 10U) == 0U || (step % 10U) == 2U ||
		     (step % 10U) == 4U;
		break;
	case APP_LED_ERROR:
		/* Three flashes followed by a longer pause, repeating. */
		on = (step % 20U) == 0U || (step % 20U) == 2U ||
		     (step % 20U) == 4U;
		break;
	default:
		on = false;
		break;
	}

	(void)gpio_pin_set_dt(&led, on ? 1 : 0);
	(void)k_work_reschedule(&led_work, K_MSEC(delay_ms));
}

int status_led_init(void)
{
	int err;

	if (!gpio_is_ready_dt(&led)) {
		return -ENODEV;
	}

	err = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
	if (err) {
		return err;
	}

	atomic_set(&phase, 0);
	(void)k_work_schedule(&led_work, K_NO_WAIT);

	return 0;
}

void status_led_set(enum app_led_state state)
{
	atomic_set(&current_state, state);
	atomic_set(&phase, 0);
	(void)k_work_reschedule(&led_work, K_NO_WAIT);
}
