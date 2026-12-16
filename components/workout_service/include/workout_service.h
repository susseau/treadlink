#pragma once

#include "esp_err.h"
#include "ftms_parse.h"
#include "workout.h"
#include "workout_trace.h"
#include <stdbool.h>
#include <stdint.h>

// Firmware adapter of the workout module (see workout.h): one workout behind a
// mutex, driven by treadmill telemetry and a 1 s tick, sending speed commands
// through ftms_cmd. It keeps the trace of the last workout until the next start.
// Every function is thread-safe.

// Call after ftms_cmd_init and before the HTTP server starts
esp_err_t workout_service_init(void);
void workout_service_set_log_cb(void (*fn)(char, const char *, ...));
// Speed and heart rate limits come from the stored configuration; a successful
// start clears the trace
workout_start_result_t workout_service_start(const workout_plan_t *plan);
// Ends the workout from any state and drops every waiting treadmill command
void workout_service_stop(void);
void workout_service_on_telemetry(const ftms_treadmill_data_t *ftms, float speed_kmh);
void workout_service_on_disconnect(void);
workout_status_t workout_service_get_status(void);
bool workout_service_is_idle(void);
uint16_t workout_service_trace_rows(void);
// Copies up to max_rows trace rows from index first under the workout lock; returns how many
uint16_t workout_service_copy_trace(uint16_t first, workout_trace_row_t *out, uint16_t max_rows);
