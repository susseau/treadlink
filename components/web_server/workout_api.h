#pragma once

#include "esp_err.h"
#include "esp_http_server.h"
#include "cJSON.h"

// HTTP API of the heart rate workout: POST /api/workout/start with a body
// of up to 6144 bytes (format in workout_plan_json.h), POST /api/workout/stop,
// GET /api/workout/plan (the last workout as it was started, 404 before the first one; format in
// workout_plan_json.h), GET /api/workout/trace (CSV of the last workout; the optional ?from=N, 0–65535,
// leaves out the rows before index N counted from 0, so past the last row only the header comes; any
// other query gives 400 invalid_from)
esp_err_t workout_api_register(httpd_handle_t server);
// "workout" object of /api/status; NULL on OOM. Caller owns the tree.
cJSON *workout_api_status_json(void);
