#pragma once

#include "esp_err.h"
#include "treadmill_telemetry.h"
#include <stdbool.h>
#include <stdint.h>

typedef void (*rsc_conn_cb_t)(bool connected);

esp_err_t rsc_server_init(rsc_conn_cb_t conn_cb);
// Remembers whether the FTMS central is busy and starts advertising when the
// policy allows it. Call after host sync and on every FTMS state change, from any task.
void rsc_server_on_central_state(bool central_busy);
esp_err_t rsc_server_notify(const rsc_data_t *data);
bool rsc_server_is_connected(void);
