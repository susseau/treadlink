#pragma once

#include "esp_err.h"
#include "esp_http_server.h"
#include "cJSON.h"

// HTTP API of the heart rate workout: POST /api/workout/start with a body
// of up to 4096 bytes (format in workout_plan_json.h), POST /api/workout/stop,
// GET /api/workout/plan (steps and id of the last workout, 404 before the first one; format in
// workout_plan_json.h), GET /api/workout/trace (CSV of the last workout)
esp_err_t workout_api_register(httpd_handle_t server);
// "workout" object of /api/status; NULL on OOM. Caller owns the tree.
cJSON *workout_api_status_json(void);
