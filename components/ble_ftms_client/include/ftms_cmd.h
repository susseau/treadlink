#pragma once

#include "cmd_queue.h"
#include "esp_err.h"
#include "ftms_cp.h"
#include <stdbool.h>
#include <stdint.h>

// The only way to write treadmill commands to the FTMS Control Point: every
// command goes through one queue (see cmd_queue.h). Commands return
// ESP_ERR_INVALID_STATE without queueing when TreadLink has no treadmill control.

// Call before the HTTP server starts and before ftms_client_init, which reports
// Control Point events to the handlers set here
esp_err_t ftms_cmd_init(void);
esp_err_t ftms_cmd_set_speed(float speed_kmh, cmdq_priority_t priority);
esp_err_t ftms_cmd_stop(void);                    // safety priority
esp_err_t ftms_cmd_set_incline(int16_t incline_01pct);
esp_err_t ftms_cmd_start(void);
// True after the treadmill granted control, until the link is lost
bool ftms_cmd_has_control(void);
// Control state for the panel; retry_in_ms counts down in FTMS_CP_DENIED
ftms_cp_status_t ftms_cmd_control_status(void);
// Treadmill telemetry confirms speed, stop and incline commands
void ftms_cmd_on_telemetry(const cmdq_telemetry_t *telemetry);
// Also forgets treadmill control
void ftms_cmd_on_disconnect(void);
// Workout end: drops every waiting command and retry
void ftms_cmd_cancel_pending(void);
