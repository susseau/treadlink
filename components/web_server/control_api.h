#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// HTTP API of the treadmill control: POST /api/control, GET /api/control/status
esp_err_t control_api_register(httpd_handle_t server);
