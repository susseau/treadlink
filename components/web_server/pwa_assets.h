#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// Files that make the panel installable as an app: GET /manifest.webmanifest, /icon-192.png, /icon-512.png
esp_err_t pwa_assets_register(httpd_handle_t server);
