#include "cmdq_axis.h"
#include <math.h>

#define SAME_TARGET_DIFFERENCE 0.005f
// Trials confirmed a gap of 0.5 s and more; the 500 ms tick stretches this one to 0.6-1.1 s
#define HOLD_MS 600
// In trials telemetry showed a taken command after up to 2.4 s
#define SETTLE_MS 2500

static bool is_same_target(const cmdq_axis_t *axis, float target)
{
    return axis->has_target && fabsf(target - axis->target) < SAME_TARGET_DIFFERENCE;
}

static bool is_settling(const cmdq_axis_t *axis, uint32_t now_ms)
{
    return axis->settling && (int32_t)(now_ms - axis->settle_until_ms) < 0;
}

void cmdq_axis_init(cmdq_axis_t *axis, float tolerance, float min_difference)
{
    *axis = (cmdq_axis_t){ .tolerance = tolerance, .min_difference = min_difference };
}

void cmdq_axis_on_telemetry(cmdq_axis_t *axis, float current)
{
    axis->has_current = true;
    axis->current = current;
    // Stays set until the next write, so a later console change does not look like approaching
    if (axis->has_target && fabsf(current - axis->target) <= axis->tolerance) {
        axis->target_reached = true;
    }
}

void cmdq_axis_on_link_lost(cmdq_axis_t *axis)
{
    cmdq_axis_t before = *axis;
    cmdq_axis_init(axis, before.tolerance, before.min_difference);
    axis->has_target = before.has_target;
    axis->target = before.target;
}

void cmdq_axis_on_sent(cmdq_axis_t *axis, float target, bool belt_moving, uint32_t now_ms)
{
    // Counted from the first write of a target, so quick repeats do not extend it
    if (!is_settling(axis, now_ms) || !is_same_target(axis, target)) {
        axis->settle_until_ms = now_ms + SETTLE_MS;
    }
    // A standing belt remembers the target without carrying it out
    axis->settling = belt_moving;
    axis->has_target = true;
    axis->target = target;
    axis->target_reached = false;
    axis->has_start = belt_moving && axis->has_current;
    axis->start = axis->current;
    axis->holding = false;
}

void cmdq_axis_restart_progress(cmdq_axis_t *axis)
{
    axis->start = axis->current;
}

bool cmdq_axis_is_approaching(const cmdq_axis_t *axis)
{
    if (axis->target_reached || !axis->has_start) return false;
    return fabsf(axis->current - axis->target) + axis->tolerance < fabsf(axis->start - axis->target);
}

bool cmdq_axis_would_be_skipped(const cmdq_axis_t *axis, float target, uint32_t now_ms)
{
    if (!axis->has_current) return false;
    // The current value written now would undo a command the treadmill has just taken
    if (is_settling(axis, now_ms) && !axis->target_reached) return false;
    return is_same_target(axis, target)
        && fabsf(axis->current - target) > axis->min_difference
        && !cmdq_axis_is_approaching(axis);
}

void cmdq_axis_hold(cmdq_axis_t *axis, uint32_t now_ms)
{
    axis->holding = true;
    axis->hold_until_ms = now_ms + HOLD_MS;
}

void cmdq_axis_on_tick(cmdq_axis_t *axis, uint32_t now_ms)
{
    // An ended period left set would look active again once the signed difference wraps after 2^31 ms
    if (!cmdq_axis_is_held(axis, now_ms)) {
        axis->holding = false;
    }
    if (!is_settling(axis, now_ms)) {
        axis->settling = false;
    }
}

bool cmdq_axis_is_held(const cmdq_axis_t *axis, uint32_t now_ms)
{
    return axis->holding && (int32_t)(now_ms - axis->hold_until_ms) < 0;
}
