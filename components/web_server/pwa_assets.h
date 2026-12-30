#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// Registers the GET routes of the embedded web files: the panel page, the tablet page with its
// styles, script and fonts, the files for installing the app, and the browser tab icons
esp_err_t pwa_assets_register(httpd_handle_t server);
