#pragma once

#include <stdint.h>

// Turns a panel command into a treadmill request within the speed and incline limits.
// No ESP-IDF or cJSON dependency; the caller reads the JSON and sends the request.

typedef struct {
    const char *action;   // NULL when missing
    double speed_kmh;     // NAN when missing
    double incline_pct;   // NAN when missing
} control_command_t;

typedef struct {
    float speed_min_kmh;
    float speed_max_kmh;
} treadmill_speed_limits_t;

typedef enum {
    CONTROL_INVALID = 0,  // unknown or missing action, or its value is missing
    CONTROL_SET_SPEED,
    CONTROL_SET_INCLINE,
    CONTROL_START,
    CONTROL_STOP,
} control_kind_t;

typedef struct {
    control_kind_t kind;
    float speed_kmh;        // CONTROL_SET_SPEED, within the limits
    int16_t incline_01pct;  // CONTROL_SET_INCLINE, within -5..15%
} control_request_t;

// A value outside the limits is moved to the nearest limit, not rejected
control_request_t treadmill_control_decide(const control_command_t *command,
                                           const treadmill_speed_limits_t *limits);
