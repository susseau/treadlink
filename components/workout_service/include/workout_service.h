#pragma once

#include "esp_err.h"
#include "ftms_parse.h"
#include "treadmill_telemetry.h"
#include "workout.h"
#include "workout_trace.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Firmware adapter of the workout module (see workout.h): one workout behind a
// mutex, driven by treadmill telemetry and a 1 s tick, sending speed commands
// through ftms_cmd. It keeps the trace of the last workout until the next start.
// Every function is thread-safe.

// Call after ftms_cmd_init and before the HTTP server starts
esp_err_t workout_service_init(void);
// Speed and heart rate limits come from the stored configuration; a successful
// start clears the trace and draws a new workout id
workout_start_result_t workout_service_start(const workout_plan_t *plan);
// Ends the workout from any state. Before the end it drops every waiting treadmill
// command, then slows the belt of a workout in progress to the minimum speed; after
// the end the waiting command stays
void workout_service_stop(void);
void workout_service_on_telemetry(const ftms_treadmill_data_t *ftms, const telemetry_sample_t *sample);
void workout_service_on_disconnect(void);
workout_status_t workout_service_get_status(void);
bool workout_service_is_idle(void);
// Random id of the workout whose trace is in memory, kept after its end; 0 before
// the first start
uint64_t workout_service_workout_id(void);
// Copies that workout as it was started and returns its id; 0 before the first start, with *started
// unchanged
uint64_t workout_service_copy_plan(workout_started_plan_t *started);
uint16_t workout_service_trace_rows(void);
// See workout_trace_write_csv. The text is built under the workout lock, so size
// bounds how long the lock is held
uint16_t workout_service_write_trace_csv(uint16_t first, char *buf, size_t size);
