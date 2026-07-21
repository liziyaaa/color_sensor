#ifndef COLOR_SERVICE_H_
#define COLOR_SERVICE_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#define BT_UUID_COLOR_SERVICE_VAL \
	BT_UUID_128_ENCODE(0xd4c10001, 0x2d65, 0x4f51, 0xbd0a, 0x8f5ea7c9a001)
#define BT_UUID_COLOR_DATA_VAL \
	BT_UUID_128_ENCODE(0xd4c10002, 0x2d65, 0x4f51, 0xbd0a, 0x8f5ea7c9a001)

#define COLOR_FLAG_CHANNEL1_VALID BIT(0)
#define COLOR_FLAG_CHANNEL2_VALID BIT(1)
#define COLOR_FLAG_CHANNEL1_SATURATED BIT(2)
#define COLOR_FLAG_CHANNEL2_SATURATED BIT(3)
#define COLOR_FLAG_BLE_CONNECTED BIT(4)
#define COLOR_FLAG_NOTIFY_ENABLED BIT(5)

enum color_packet_status {
	COLOR_STATUS_OK = 0,
	COLOR_STATUS_CHANNEL1_ERROR = 1,
	COLOR_STATUS_CHANNEL2_ERROR = 2,
	COLOR_STATUS_BOTH_CHANNELS_ERROR = 3,
	COLOR_STATUS_BLE_NOT_READY = 4,
	COLOR_STATUS_BLE_SEND_ERROR = 5,
	COLOR_STATUS_SATURATED = 6,
};

struct __packed color_ble_packet {
	uint16_t sequence_le;
	uint8_t flags;
	uint8_t status;
	uint16_t channel1_clear_le;
	uint16_t channel1_red_le;
	uint16_t channel1_green_le;
	uint16_t channel1_blue_le;
	uint16_t channel2_clear_le;
	uint16_t channel2_red_le;
	uint16_t channel2_green_le;
	uint16_t channel2_blue_le;
};

void color_service_store(const struct color_ble_packet *packet);
int color_service_notify(void);
bool color_service_notifications_enabled(void);
void color_service_disconnected(void);

#endif /* COLOR_SERVICE_H_ */
