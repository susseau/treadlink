#pragma once

#include "esp_err.h"
#include "host/ble_gap.h"
#include <stdint.h>

// Reconnect cycle of the FTMS client: remembers the treadmill to return to and plans the
// attempts. The GAP handler of ble_ftms_client.c reports the connection events to it.

// gap_cb receives the events of every connection this module starts
void ftms_listen_init(ble_gap_event_fn *gap_cb);
esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type);
// A user connect starts a new failure series, not the slow mode of an abandoned one
void ftms_listen_reset_series(void);

void ftms_listen_on_connected(void);
void ftms_listen_on_connect_failed(int status);
// Sets the state the lost link leaves behind; before the GATT reset and the connection callback
void ftms_listen_on_link_lost(void);
// Plans the return to the lost treadmill; after the connection callback
void ftms_listen_resume(void);
