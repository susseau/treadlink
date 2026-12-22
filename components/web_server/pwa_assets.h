#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// Embedded panel files: GET / (panel page), /manifest.webmanifest, /icon-192.png,
// /icon-512.png (app install), /favicon.svg, /favicon.ico (browser tab)
esp_err_t pwa_assets_register(httpd_handle_t server);
