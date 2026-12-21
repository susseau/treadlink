#pragma once

#include "ble_ftms_client.h"

// Creates the state lock; called before any other state function
void ftms_state_init(void);
// State of the FTMS client shared by the files of the ble_ftms_client component
void ftms_client_set_state(ftms_state_t new_state);
// Starts a scan on the NimBLE host task; a refused start returns the state to IDLE and logs
void ftms_scan_begin(void);
// Stops the discovery timeout once Treadmill Data streams
void ftms_client_discovery_done(void);
// Marks the next reported connection as a new session; the host calls it when it accepts a
// listen request, so a link that won before the request stays in its own session
void ftms_client_begin_session(void);
// Closes the treadmill link; ESP_FAIL when NimBLE refuses
esp_err_t ftms_client_terminate_link(void);
