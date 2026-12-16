#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// HTTP API of the firmware update: POST /api/ota with the raw app image as the body
esp_err_t ota_api_register(httpd_handle_t server);
