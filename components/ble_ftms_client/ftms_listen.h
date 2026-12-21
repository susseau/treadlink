#pragma once

#include "esp_err.h"
#include "host/ble_gap.h"
#include <stdbool.h>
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
// Takes a link that came up. false: nobody listens for it any more and the module closes it, so
// the handler must not report it as connected.
bool ftms_listen_on_link_up(uint16_t conn_handle);
// Takes a link that went down. true: it was a link the module closed and the handler never
// reported as connected, so the handler has nothing to tear down or report. A waiting request
// starts here, before the handler tears a reported link down.
bool ftms_listen_on_link_down(uint16_t conn_handle);
void ftms_listen_on_connect_failed(int status);
// Sets the state the lost link leaves behind, unless ftms_listen_on_link_down already did;
// before the GATT reset and the connection callback
void ftms_listen_on_link_lost(void);
// Plans the listen for the lost treadmill; after the connection callback
void ftms_listen_resume(void);
