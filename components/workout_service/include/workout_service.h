#pragma once

#include "esp_err.h"
#include "ftms_parse.h"
#include "workout.h"
#include <stdbool.h>

// Firmware adapter of the workout module (see workout.h): one workout behind a
// mutex, driven by treadmill telemetry and a 1 s tick, sending speed commands
// through ftms_cmd. Every function is thread-safe.

// Call after ftms_cmd_init and before the HTTP server starts
esp_err_t workout_service_init(void);
void workout_service_set_log_cb(void (*fn)(char, const char *, ...));
// Speed and heart rate limits come from the stored configuration
workout_start_result_t workout_service_start(const workout_plan_t *plan);
// Ends the workout from any state and drops every waiting treadmill command
void workout_service_stop(void);
void workout_service_on_telemetry(const ftms_treadmill_data_t *ftms, float speed_kmh);
void workout_service_on_disconnect(void);
workout_status_t workout_service_get_status(void);
bool workout_service_is_idle(void);
