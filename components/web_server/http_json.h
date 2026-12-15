#pragma once

#include "cJSON.h"
#include "esp_http_server.h"
#include <stdbool.h>

// JSON helpers shared by the HTTP handlers of the web_server component

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body);
// true when item is a number with an exact int value
bool http_json_is_integer(const cJSON *item);
