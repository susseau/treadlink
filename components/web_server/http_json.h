#pragma once

#include "cJSON.h"
#include "esp_http_server.h"
#include <stdbool.h>

// JSON helpers shared by the HTTP handlers of the web_server component

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body);
// Prints and sends obj, taking ownership (always freed); NULL obj or a failed print answers 500 oom
esp_err_t http_json_send_obj(httpd_req_t *req, const char *status, cJSON *obj);
// true when item is a number with an exact int value
bool http_json_is_integer(const cJSON *item);
// Reads a JSON request body into buf; on failure answers 400 itself and returns NULL
cJSON *http_json_receive(httpd_req_t *req, char *buf, size_t buf_size);
// Answers 200 with body and Connection: close, then restarts the device
esp_err_t http_json_send_restart(httpd_req_t *req, const char *body);
