#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// HTTP API of the settings: GET and POST /api/config, POST /api/garmin-url
esp_err_t config_api_register(httpd_handle_t server);
