#pragma once

#include "ble_ftms_client.h"

// State of the FTMS client shared by the files of the ble_ftms_client component
void ftms_client_set_state(ftms_state_t new_state);
// Stops the reconnect timer and forgets the reconnect target
void ftms_client_cancel_reconnect(void);
