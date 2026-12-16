#pragma once

#include "esp_err.h"
#include "esp_http_server.h"
#include <stddef.h>

// Registration of HTTP routes shared by the web_server component

// Registers every route; logs each failure as an 'E' entry; returns the first error or ESP_OK
esp_err_t http_routes_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count);
