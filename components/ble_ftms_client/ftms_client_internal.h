#pragma once

#include "ble_ftms_client.h"

// Creates the state lock; called before any other state function
void ftms_state_init(void);
// State of the FTMS client shared by the files of the ble_ftms_client component
void ftms_client_set_state(ftms_state_t new_state);
// Stops the reconnect timer and forgets the reconnect target
void ftms_client_cancel_reconnect(void);
// Stops the discovery timeout once Treadmill Data streams
void ftms_client_discovery_done(void);
// Closes the treadmill link; ESP_FAIL when NimBLE refuses
esp_err_t ftms_client_terminate_link(void);
// Marks the connection now being requested as a new session; the connection callback reads it
// through ftms_client_connection_is_new
void ftms_client_begin_session(void);
