#pragma once

#include "esp_err.h"
#include "esp_http_server.h"
#include <stddef.h>

// HTTP API of the heart rate workout: POST /api/workout/start and /api/workout/stop,
// GET /api/workout/trace (CSV of the last workout)
esp_err_t workout_api_register(httpd_handle_t server);
// Appends "workout":{...} body (without the key) to buf; returns snprintf length.
int workout_api_status_json(char *buf, size_t size);
