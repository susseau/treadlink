#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// Called after POST /api/connect saved the treadmill; addr is "AA:BB:CC:DD:EE:FF"
typedef void (*treadmill_saved_cb_t)(const char *name, const char *addr);

// HTTP API of the treadmill connection: POST /api/scan, GET /api/scan/results,
// POST /api/connect, POST /api/disconnect, POST /api/reconnect
esp_err_t treadmill_api_register(httpd_handle_t server, treadmill_saved_cb_t on_saved);
