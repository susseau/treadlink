#pragma once

#include "ble_ftms_client.h"
#include "host/ble_gap.h"

// GATT side of the treadmill link: discovery, subscriptions and Control Point writes
void ftms_gatt_init(ftms_data_cb_t data_cb);
// Raises the MTU, then discovers FTMS and subscribes to Treadmill Data on a new connection
void ftms_gatt_start(uint16_t conn_handle);
// Forgets handles and control after the link is lost
void ftms_gatt_reset(void);
void ftms_gatt_on_notify_rx(const struct ble_gap_event *event);
