#include "color_service.h"

#include <errno.h>
#include <string.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#define BT_UUID_COLOR_SERVICE BT_UUID_DECLARE_128(BT_UUID_COLOR_SERVICE_VAL)
#define BT_UUID_COLOR_DATA BT_UUID_DECLARE_128(BT_UUID_COLOR_DATA_VAL)

BUILD_ASSERT(sizeof(struct color_ble_packet) == 20,
	     "The notification packet must fit the default ATT payload");

static struct color_ble_packet latest_packet;
static K_MUTEX_DEFINE(packet_mutex);
static atomic_t notify_enabled;

static ssize_t read_color_data(struct bt_conn *conn,
			       const struct bt_gatt_attr *attr, void *buf,
			       uint16_t len, uint16_t offset)
{
	struct color_ble_packet snapshot;

	ARG_UNUSED(attr);

	k_mutex_lock(&packet_mutex, K_FOREVER);
	snapshot = latest_packet;
	k_mutex_unlock(&packet_mutex);

	return bt_gatt_attr_read(conn, attr, buf, len, offset,
				 &snapshot, sizeof(snapshot));
}

static void color_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	atomic_set(&notify_enabled, value == BT_GATT_CCC_NOTIFY);
}

BT_GATT_SERVICE_DEFINE(color_service,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_COLOR_SERVICE),
	BT_GATT_CHARACTERISTIC(BT_UUID_COLOR_DATA,
		BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
		BT_GATT_PERM_READ, read_color_data, NULL, NULL),
	BT_GATT_CCC(color_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE));

void color_service_store(const struct color_ble_packet *packet)
{
	k_mutex_lock(&packet_mutex, K_FOREVER);
	latest_packet = *packet;
	k_mutex_unlock(&packet_mutex);
}

int color_service_notify(void)
{
	int err;

	if (!color_service_notifications_enabled()) {
		return -EACCES;
	}

	k_mutex_lock(&packet_mutex, K_FOREVER);
	err = bt_gatt_notify(NULL, &color_service.attrs[2],
			     &latest_packet, sizeof(latest_packet));
	k_mutex_unlock(&packet_mutex);

	return err;
}

bool color_service_notifications_enabled(void)
{
	return atomic_get(&notify_enabled) != 0;
}

void color_service_disconnected(void)
{
	atomic_clear(&notify_enabled);
}
