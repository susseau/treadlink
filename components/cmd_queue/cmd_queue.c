#include "cmd_queue.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CONFIRM_TIMEOUT_MS 6000
#define SPEED_TOLERANCE_KMH 0.15f
// Speed commands differ by 0.1 km/h, so the threshold has to be below that step
#define SPEED_MIN_DIFFERENCE_KMH 0.05f
#define INCLINE_TOLERANCE_01PCT 2.0f
// Telemetry has whole 0.1% steps, so this makes every other value different
#define INCLINE_MIN_DIFFERENCE_01PCT 0.5f
#define STOPPED_SPEED_KMH 0.05f
#define NORMAL_MAX_ATTEMPTS 2
#define LOG_TEXT_SIZE 64

static void send_next(cmdq_t *q, uint32_t now_ms);
static void retry_or_give_up(cmdq_t *q, const cmdq_track_t *track);

void cmdq_init(cmdq_t *q, const cmdq_io_t *io)
{
    memset(q, 0, sizeof(*q));
    q->io = *io;
    cmdq_axis_init(&q->speed_axis, SPEED_TOLERANCE_KMH, SPEED_MIN_DIFFERENCE_KMH);
    cmdq_axis_init(&q->incline_axis, INCLINE_TOLERANCE_01PCT, INCLINE_MIN_DIFFERENCE_01PCT);
}

void cmdq_reset(cmdq_t *q)
{
    cmdq_t before = *q;
    cmdq_init(q, &before.io);
    q->speed_axis = before.speed_axis;
    cmdq_axis_on_link_lost(&q->speed_axis);
    q->incline_axis = before.incline_axis;
    cmdq_axis_on_link_lost(&q->incline_axis);
}

void cmdq_cancel_pending(cmdq_t *q)
{
    cmdq_t before = *q;
    cmdq_init(q, &before.io);
    q->write_in_progress = before.write_in_progress;
    q->belt_moving = before.belt_moving;
    q->speed_axis = before.speed_axis;
    q->incline_axis = before.incline_axis;
}

// NULL for start and stop, which set no value
static cmdq_axis_t *axis_of(cmdq_t *q, cmdq_kind_t kind)
{
    if (kind == CMDQ_SET_SPEED) return &q->speed_axis;
    if (kind == CMDQ_SET_INCLINE) return &q->incline_axis;
    return NULL;
}

static cmdq_track_t *track_of(cmdq_t *q, cmdq_kind_t kind)
{
    return kind == CMDQ_SET_INCLINE ? &q->incline_track : &q->main_track;
}

static cmdq_slot_t *normal_slot_of(cmdq_t *q, cmdq_kind_t kind)
{
    return kind == CMDQ_SET_SPEED ? &q->speed_slot : &q->other_slot;
}

static void fill_slot(cmdq_slot_t *slot, cmdq_command_t cmd, uint8_t attempts_made)
{
    slot->waiting = true;
    slot->cmd = cmd;
    slot->attempts_made = attempts_made;
}

// A normal speed sent now would override the safety command before the treadmill confirms it
static bool is_safety_pending(const cmdq_t *q)
{
    return q->safety_slot.waiting
        || (q->main_track.tracking && q->main_track.tracked.priority == CMDQ_SAFETY);
}

static void log_rejected_speed(const cmdq_t *q, float speed_kmh)
{
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Pominięto prędkość %.1f km/h: czeka komenda bezpieczeństwa",
             (double)speed_kmh);
    q->io.log('W', text, q->io.ctx);
}

static bool is_same_speed(const cmdq_command_t *a, const cmdq_command_t *b)
{
    return a->kind == CMDQ_SET_SPEED && b->kind == CMDQ_SET_SPEED
        && fabsf(a->speed_kmh - b->speed_kmh) < SPEED_MIN_DIFFERENCE_KMH;
}

// The regulator repeats a speed the treadmill ignores before its retry times out. Counting
// attempts from zero each time would never reach the warning
static uint8_t count_timed_out_attempts(const cmdq_t *q, const cmdq_command_t *cmd)
{
    if (q->speed_slot.waiting && is_same_speed(&q->speed_slot.cmd, cmd)) {
        return q->speed_slot.attempts_made;
    }
    const cmdq_track_t *track = &q->main_track;
    // The last attempt still has time to be confirmed
    return track->tracking && is_same_speed(&track->tracked, cmd) ? track->tracked_attempts - 1 : 0;
}

void cmdq_push(cmdq_t *q, cmdq_command_t cmd, uint32_t now_ms)
{
    if (cmd.kind == CMDQ_SET_SPEED && cmd.priority == CMDQ_NORMAL && is_safety_pending(q)) {
        log_rejected_speed(q, cmd.speed_kmh);
        return;
    }
    if (cmd.priority == CMDQ_SAFETY) {
        fill_slot(&q->safety_slot, cmd, 0);
        q->speed_slot.waiting = false;
        q->other_slot.waiting = false;
        q->incline_track.tracking = false;
    } else {
        fill_slot(normal_slot_of(q, cmd.kind), cmd, count_timed_out_attempts(q, &cmd));
    }
    send_next(q, now_ms);
}

void cmdq_on_write_done(cmdq_t *q, uint32_t now_ms)
{
    q->write_in_progress = false;
    send_next(q, now_ms);
}

static bool is_confirmed_by_telemetry(cmdq_t *q, const cmdq_track_t *track)
{
    const cmdq_axis_t *axis = axis_of(q, track->tracked.kind);
    return axis != NULL ? axis->target_reached : !q->belt_moving;
}

static void confirm_by_telemetry(cmdq_t *q, cmdq_track_t *track)
{
    if (track->tracking && is_confirmed_by_telemetry(q, track)) {
        track->tracking = false;
    }
}

void cmdq_on_telemetry(cmdq_t *q, const cmdq_telemetry_t *telemetry)
{
    q->belt_moving = telemetry->speed_kmh > STOPPED_SPEED_KMH && !telemetry->belt_stopped;
    cmdq_axis_on_telemetry(&q->speed_axis, telemetry->speed_kmh);
    if (telemetry->has_incline) {
        cmdq_axis_on_telemetry(&q->incline_axis, telemetry->incline_01pct);
    }
    confirm_by_telemetry(q, &q->main_track);
    confirm_by_telemetry(q, &q->incline_track);
}

// The treadmill does not change the incline while the belt stands, and an unknown incline
// cannot show whether the command was taken: neither a retry nor a warning would make sense
static bool is_result_unknowable(const cmdq_t *q, cmdq_kind_t kind)
{
    return kind == CMDQ_SET_INCLINE && (!q->belt_moving || !q->incline_axis.has_current);
}

static void on_confirm_timeout(cmdq_t *q, cmdq_track_t *track, uint32_t now_ms)
{
    cmdq_axis_t *axis = axis_of(q, track->tracked.kind);
    // The treadmill took the command and is still changing the value; a retry would disturb it
    if (axis != NULL && cmdq_axis_is_approaching(axis)) {
        track->tracked_deadline_ms = now_ms + CONFIRM_TIMEOUT_MS;
        cmdq_axis_restart_progress(axis);
        return;
    }
    track->tracking = false;
    if (is_result_unknowable(q, track->tracked.kind)) return;
    retry_or_give_up(q, track);
}

static void check_deadline(cmdq_t *q, cmdq_track_t *track, uint32_t now_ms)
{
    // Signed difference keeps the deadline check valid across the uint32 ms wrap
    if (track->tracking && (int32_t)(now_ms - track->tracked_deadline_ms) >= 0) {
        on_confirm_timeout(q, track, now_ms);
    }
}

void cmdq_tick(cmdq_t *q, uint32_t now_ms)
{
    check_deadline(q, &q->main_track, now_ms);
    check_deadline(q, &q->incline_track, now_ms);
    cmdq_axis_on_tick(&q->speed_axis, now_ms);
    cmdq_axis_on_tick(&q->incline_axis, now_ms);
    send_next(q, now_ms);
}

static void log_not_accepted(const cmdq_t *q, const cmdq_command_t *cmd)
{
    char text[LOG_TEXT_SIZE];
    if (cmd->kind == CMDQ_SET_INCLINE) {
        snprintf(text, sizeof(text), "Bieżnia nie przyjęła nachylenia %.1f%%",
                 cmd->incline_01pct / 10.0);
    } else {
        snprintf(text, sizeof(text), "Bieżnia nie przyjęła prędkości %.1f km/h",
                 (double)cmd->speed_kmh);
    }
    q->io.log('W', text, q->io.ctx);
}

static void retry_or_give_up(cmdq_t *q, const cmdq_track_t *track)
{
    const cmdq_command_t *cmd = &track->tracked;
    if (cmd->priority == CMDQ_SAFETY) {
        if (!q->safety_slot.waiting) {
            fill_slot(&q->safety_slot, *cmd, track->tracked_attempts);
        }
        return;
    }
    if (track->tracked_attempts >= NORMAL_MAX_ATTEMPTS) {
        log_not_accepted(q, cmd);
        return;
    }
    // A waiting safety command already dropped the normal speed; a retry must not follow it.
    // An incline still tracked here was sent after that safety command, so it may be retried
    if (cmd->kind == CMDQ_SET_SPEED && q->safety_slot.waiting) return;

    cmdq_slot_t *slot = normal_slot_of(q, cmd->kind);
    if (!slot->waiting) {
        fill_slot(slot, *cmd, track->tracked_attempts);
    }
}

static bool is_ready(cmdq_t *q, const cmdq_slot_t *slot, uint32_t now_ms)
{
    if (!slot->waiting) return false;
    const cmdq_axis_t *axis = axis_of(q, slot->cmd.kind);
    return axis == NULL || !cmdq_axis_is_held(axis, now_ms);
}

static cmdq_slot_t *next_ready_slot(cmdq_t *q, uint32_t now_ms)
{
    if (is_ready(q, &q->safety_slot, now_ms)) return &q->safety_slot;
    if (is_ready(q, &q->speed_slot, now_ms)) return &q->speed_slot;
    if (is_ready(q, &q->other_slot, now_ms)) return &q->other_slot;
    return NULL;
}

static float value_of(const cmdq_command_t *cmd)
{
    return cmd->kind == CMDQ_SET_INCLINE ? cmd->incline_01pct : cmd->speed_kmh;
}

static bool needs_current_value_first(cmdq_t *q, const cmdq_command_t *cmd, uint32_t now_ms)
{
    const cmdq_axis_t *axis = axis_of(q, cmd->kind);
    return axis != NULL && q->belt_moving
        && cmdq_axis_would_be_skipped(axis, value_of(cmd), now_ms);
}

static bool start_write(cmdq_t *q, const cmdq_command_t *cmd, uint32_t now_ms)
{
    if (!q->io.write(cmd, q->io.ctx)) return false;

    q->write_in_progress = true;
    cmdq_axis_t *axis = axis_of(q, cmd->kind);
    if (axis != NULL) {
        cmdq_axis_on_sent(axis, value_of(cmd), q->belt_moving, now_ms);
    }
    return true;
}

static cmdq_command_t with_current_value(const cmdq_t *q, cmdq_command_t cmd)
{
    if (cmd.kind == CMDQ_SET_INCLINE) {
        cmd.incline_01pct = (int16_t)q->incline_axis.current;
    } else {
        cmd.speed_kmh = q->speed_axis.current;
    }
    return cmd;
}

// The treadmill skips a target equal to the last one it got. Writing the current value
// changes that last target without moving the treadmill; the real target follows after the hold.
static void send_current_value(cmdq_t *q, const cmdq_command_t *cmd, uint32_t now_ms)
{
    cmdq_command_t current = with_current_value(q, *cmd);
    if (!start_write(q, &current, now_ms)) return;

    cmdq_axis_hold(axis_of(q, cmd->kind), now_ms);
    cmdq_track_t *track = track_of(q, cmd->kind);
    if (track->tracked.kind == cmd->kind) {
        track->tracking = false;
    }
}

static void start_tracking(cmdq_t *q, const cmdq_slot_t *slot, uint32_t now_ms)
{
    *track_of(q, slot->cmd.kind) = (cmdq_track_t){
        .tracking = true,
        .tracked = slot->cmd,
        .tracked_attempts = slot->attempts_made + 1,
        .tracked_deadline_ms = now_ms + CONFIRM_TIMEOUT_MS,
    };
}

static void send_next(cmdq_t *q, uint32_t now_ms)
{
    if (q->write_in_progress) return;

    cmdq_slot_t *slot = next_ready_slot(q, now_ms);
    if (slot == NULL) return;
    if (needs_current_value_first(q, &slot->cmd, now_ms)) {
        send_current_value(q, &slot->cmd, now_ms);
        return;
    }
    // A write that did not start stays in its slot until the next tick
    if (!start_write(q, &slot->cmd, now_ms)) return;

    slot->waiting = false;
    // Telemetry has nothing to confirm a start with; its write alone is enough
    if (slot->cmd.kind == CMDQ_START) return;
    start_tracking(q, slot, now_ms);
}
