#pragma once

#include <stdbool.h>
#include <stdint.h>

// One value set on the treadmill (speed in km/h or incline in 0.1%): what telemetry
// shows, what was written last and whether the treadmill would skip a new target.

// Fields are written only by cmdq_axis.c; the type is public for static allocation.
typedef struct {
    float tolerance;        // closer than this confirms the target
    float min_difference;   // closer than this is the same value
    bool has_current;
    float current;          // last telemetry
    bool has_target;
    float target;           // last value written to the treadmill
    bool target_reached;
    bool has_start;
    float start;            // current at the write, moving belt only
    bool settling;          // target written too recently for telemetry to show its effect
    uint32_t settle_until_ms;
    bool holding;
    uint32_t hold_until_ms;
} cmdq_axis_t;

void cmdq_axis_init(cmdq_axis_t *axis, float tolerance, float min_difference);
void cmdq_axis_on_telemetry(cmdq_axis_t *axis, float current);
// Link lost: the treadmill still remembers the target, the rest is unknown
void cmdq_axis_on_link_lost(cmdq_axis_t *axis);
void cmdq_axis_on_sent(cmdq_axis_t *axis, float target, bool belt_moving, uint32_t now_ms);
// Progress is measured again from the current value
void cmdq_axis_restart_progress(cmdq_axis_t *axis);
bool cmdq_axis_is_approaching(const cmdq_axis_t *axis);
bool cmdq_axis_would_be_skipped(const cmdq_axis_t *axis, float target, uint32_t now_ms);
// Lasts until its time passes or the next cmdq_axis_on_sent
void cmdq_axis_hold(cmdq_axis_t *axis, uint32_t now_ms);
void cmdq_axis_on_tick(cmdq_axis_t *axis, uint32_t now_ms);
bool cmdq_axis_is_held(const cmdq_axis_t *axis, uint32_t now_ms);
