#pragma once

#include "device_status.h"

// Measurements are 0 while the treadmill is not connected.
// Each field comes from a separate read, so the state is not atomic: a change between
// the reads can mix the old and the new state.
// Do not call it from ftms_state_cb_t: that callback runs holding the FTMS state lock.
device_status_t device_status_read(void);
