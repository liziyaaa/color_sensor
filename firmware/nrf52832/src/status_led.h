#ifndef STATUS_LED_H_
#define STATUS_LED_H_

enum app_led_state {
	APP_LED_BOOT = 0,
	APP_LED_ADVERTISING,
	APP_LED_CONNECTED,
	APP_LED_SAMPLING,
	APP_LED_SENDING,
	APP_LED_SUCCESS,
	APP_LED_ERROR,
};

int status_led_init(void);
void status_led_set(enum app_led_state state);

#endif /* STATUS_LED_H_ */
