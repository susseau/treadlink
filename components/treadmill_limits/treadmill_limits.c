#include "treadmill_limits.h"
#include <math.h>
#include <string.h>

#define MIN_INCLINE_PCT -5.0
#define MAX_INCLINE_PCT 15.0

static control_request_t decide_speed(double requested_kmh, const treadmill_speed_limits_t *limits);
static control_request_t decide_incline(double requested_pct);
static double clamp(double requested, double min, double max);

control_request_t treadmill_control_decide(const control_command_t *command,
                                           const treadmill_speed_limits_t *limits)
{
    const control_request_t invalid = {.kind = CONTROL_INVALID};
    if (!command->action) return invalid;

    if (strcmp(command->action, "set_speed") == 0) return decide_speed(command->speed_kmh, limits);
    if (strcmp(command->action, "set_incline") == 0) return decide_incline(command->incline_pct);
    if (strcmp(command->action, "start") == 0) return (control_request_t){.kind = CONTROL_START};
    if (strcmp(command->action, "stop") == 0) return (control_request_t){.kind = CONTROL_STOP};
    return invalid;
}

static control_request_t decide_speed(double requested_kmh, const treadmill_speed_limits_t *limits)
{
    if (isnan(requested_kmh)) return (control_request_t){.kind = CONTROL_INVALID};

    double speed_kmh = clamp(requested_kmh, limits->speed_min_kmh, limits->speed_max_kmh);
    return (control_request_t){.kind = CONTROL_SET_SPEED, .speed_kmh = (float)speed_kmh};
}

static control_request_t decide_incline(double requested_pct)
{
    if (isnan(requested_pct)) return (control_request_t){.kind = CONTROL_INVALID};

    double incline_pct = clamp(requested_pct, MIN_INCLINE_PCT, MAX_INCLINE_PCT);
    return (control_request_t){.kind = CONTROL_SET_INCLINE, .incline_01pct = (int16_t)lround(incline_pct * 10.0)};
}

// Works in double: casting an out-of-range value to float or int16_t is undefined, so cast only the result
static double clamp(double requested, double min, double max)
{
    if (requested > max) return max;
    if (requested < min) return min;
    return requested;
}
