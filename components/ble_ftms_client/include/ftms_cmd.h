#pragma once

#include "cmd_queue.h"
#include "esp_err.h"
#include <stdint.h>

// The only way to write treadmill commands to the FTMS Control Point: every
// command goes through one queue (see cmd_queue.h). Commands return
// ESP_ERR_INVALID_STATE without queueing when TreadLink has no treadmill control.

// Call before the HTTP server starts; ftms_client_init may come later, since
// commands are refused until the treadmill grants control anyway
esp_err_t ftms_cmd_init(void);
void ftms_cmd_set_log_cb(void (*fn)(char, const char *, ...));
esp_err_t ftms_cmd_set_speed(float speed_kmh, cmdq_priority_t priority);
esp_err_t ftms_cmd_stop(void);                    // safety priority
esp_err_t ftms_cmd_set_incline(int16_t incline_01pct);
esp_err_t ftms_cmd_start(void);
// Treadmill telemetry confirms speed and stop commands
void ftms_cmd_on_telemetry(float speed_kmh, uint16_t elapsed_s);
void ftms_cmd_on_disconnect(void);
// Workout end: drops every waiting command and retry
void ftms_cmd_cancel_pending(void);
