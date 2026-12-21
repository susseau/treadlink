#pragma once

#include "esp_err.h"
#include "host/ble_gap.h"
#include <stdint.h>

// Listen cycle of the FTMS client: keeps a connect pending for the saved treadmill, so the link
// comes up with its first advertisement. Requests from any task go through a mailbox to the
// NimBLE host task; the GAP handler of ble_ftms_client.c reports the connection events, on that
// task.

// gap_cb receives the events of every connection this module starts; after nimble_port_init
void ftms_listen_init(ble_gap_event_fn *gap_cb);
// Asks the host to listen for this treadmill; always ESP_OK, the host logs a refusal
esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type);

void ftms_listen_on_connected(void);
void ftms_listen_on_connect_failed(int status);
// Sets the state the lost link leaves behind; before the GATT reset and the connection callback
void ftms_listen_on_link_lost(void);
// Plans the listen for the lost treadmill; after the connection callback
void ftms_listen_resume(void);
