#pragma once

#include "esp_err.h"

esp_err_t ble_common_init(void);

typedef void (*ble_host_ready_cb_t)(void);

// Starts the NimBLE host task. on_ready is called from the host task after
// every sync, including the re-sync that follows a host reset.
void ble_host_start(ble_host_ready_cb_t on_ready);
