#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// HTTP API of the treadmill connection: POST /api/scan, GET /api/scan/results,
// POST /api/connect, POST /api/disconnect
esp_err_t treadmill_api_register(httpd_handle_t server);
