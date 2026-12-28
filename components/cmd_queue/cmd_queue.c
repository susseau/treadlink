#include "cmd_queue.h"
#include <stdio.h>
#include <string.h>

#define CONFIRM_TIMEOUT_MS 6000
#define SPEED_TOLERANCE_KMH 0.15f
// Speed commands differ by 0.1 km/h, so the threshold has to be below that step
#define SPEED_MIN_DIFFERENCE_KMH 0.05f
#define STOPPED_SPEED_KMH 0.05f
#define NORMAL_MAX_ATTEMPTS 2
#define LOG_TEXT_SIZE 64

static void send_next(cmdq_t *q, uint32_t now_ms);
static void retry_or_give_up(cmdq_t *q);

void cmdq_init(cmdq_t *q, const cmdq_io_t *io)
{
    memset(q, 0, sizeof(*q));
    q->io = *io;
    cmdq_axis_init(&q->speed_axis, SPEED_TOLERANCE_KMH, SPEED_MIN_DIFFERENCE_KMH);
}

void cmdq_reset(cmdq_t *q)
{
    cmdq_t before = *q;
    cmdq_init(q, &before.io);
    q->speed_axis = before.speed_axis;
    cmdq_axis_on_link_lost(&q->speed_axis);
}

void cmdq_cancel_pending(cmdq_t *q)
{
    cmdq_t before = *q;
    cmdq_init(q, &before.io);
    q->write_in_progress = before.write_in_progress;
    q->belt_moving = before.belt_moving;
    q->speed_axis = before.speed_axis;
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
    } else if (cmd.kind == CMDQ_SET_SPEED) {
        fill_slot(&q->speed_slot, cmd, 0);
    } else {
        fill_slot(&q->other_slot, cmd, 0);
    }
    send_next(q, now_ms);
}

void cmdq_on_write_done(cmdq_t *q, uint32_t now_ms)
{
    q->write_in_progress = false;
    send_next(q, now_ms);
}

static bool is_confirmed_by_telemetry(const cmdq_t *q, float speed_kmh, bool belt_stopped)
{
    if (q->main_track.tracked.kind == CMDQ_SET_SPEED) {
        return q->speed_axis.target_reached;
    }
    return speed_kmh <= STOPPED_SPEED_KMH || belt_stopped;
}

void cmdq_on_telemetry(cmdq_t *q, float speed_kmh, bool belt_stopped)
{
    q->belt_moving = speed_kmh > STOPPED_SPEED_KMH && !belt_stopped;
    cmdq_axis_on_telemetry(&q->speed_axis, speed_kmh);
    if (q->main_track.tracking && is_confirmed_by_telemetry(q, speed_kmh, belt_stopped)) {
        q->main_track.tracking = false;
    }
}

static bool is_tracked_speed_approaching(const cmdq_t *q)
{
    return q->main_track.tracked.kind == CMDQ_SET_SPEED && cmdq_axis_is_approaching(&q->speed_axis);
}

static void on_confirm_timeout(cmdq_t *q, uint32_t now_ms)
{
    // The treadmill took the command and is still changing speed; a retry would disturb it
    if (is_tracked_speed_approaching(q)) {
        q->main_track.tracked_deadline_ms = now_ms + CONFIRM_TIMEOUT_MS;
        cmdq_axis_restart_progress(&q->speed_axis);
        return;
    }
    q->main_track.tracking = false;
    retry_or_give_up(q);
}

void cmdq_tick(cmdq_t *q, uint32_t now_ms)
{
    // Signed difference keeps the deadline check valid across the uint32 ms wrap
    if (q->main_track.tracking && (int32_t)(now_ms - q->main_track.tracked_deadline_ms) >= 0) {
        on_confirm_timeout(q, now_ms);
    }
    cmdq_axis_on_tick(&q->speed_axis, now_ms);
    send_next(q, now_ms);
}

static void retry_or_give_up(cmdq_t *q)
{
    if (q->main_track.tracked.priority == CMDQ_SAFETY) {
        if (!q->safety_slot.waiting) {
            fill_slot(&q->safety_slot, q->main_track.tracked, q->main_track.tracked_attempts);
        }
        return;
    }
    if (q->main_track.tracked_attempts >= NORMAL_MAX_ATTEMPTS) {
        char text[LOG_TEXT_SIZE];
        snprintf(text, sizeof(text), "Bieżnia nie przyjęła prędkości %.1f km/h",
                 (double)q->main_track.tracked.speed_kmh);
        q->io.log('W', text, q->io.ctx);
        return;
    }
    // A waiting safety command already dropped normal ones; a retry must not follow it
    if (!q->speed_slot.waiting && !q->safety_slot.waiting) {
        fill_slot(&q->speed_slot, q->main_track.tracked, q->main_track.tracked_attempts);
    }
}

static bool is_ready(const cmdq_t *q, const cmdq_slot_t *slot, uint32_t now_ms)
{
    if (!slot->waiting) return false;
    return slot->cmd.kind != CMDQ_SET_SPEED || !cmdq_axis_is_held(&q->speed_axis, now_ms);
}

static cmdq_slot_t *next_ready_slot(cmdq_t *q, uint32_t now_ms)
{
    if (is_ready(q, &q->safety_slot, now_ms)) return &q->safety_slot;
    if (is_ready(q, &q->speed_slot, now_ms)) return &q->speed_slot;
    if (is_ready(q, &q->other_slot, now_ms)) return &q->other_slot;
    return NULL;
}

static bool is_confirmed_by_write_alone(cmdq_kind_t kind)
{
    return kind == CMDQ_SET_INCLINE || kind == CMDQ_START;
}

static bool needs_current_speed_first(const cmdq_t *q, const cmdq_command_t *cmd)
{
    return cmd->kind == CMDQ_SET_SPEED && q->belt_moving
        && cmdq_axis_would_be_skipped(&q->speed_axis, cmd->speed_kmh);
}

static bool start_write(cmdq_t *q, const cmdq_command_t *cmd)
{
    if (!q->io.write(cmd, q->io.ctx)) return false;

    q->write_in_progress = true;
    if (cmd->kind == CMDQ_SET_SPEED) {
        cmdq_axis_on_sent(&q->speed_axis, cmd->speed_kmh, q->belt_moving);
    }
    return true;
}

// The treadmill skips a target equal to the last one it got. Writing the current speed
// changes that last target without changing the belt speed; the real target follows after the hold.
static void send_current_speed(cmdq_t *q, cmdq_priority_t priority, uint32_t now_ms)
{
    cmdq_command_t cmd = { .kind = CMDQ_SET_SPEED, .priority = priority,
                           .speed_kmh = q->speed_axis.current };
    if (!start_write(q, &cmd)) return;

    cmdq_axis_hold(&q->speed_axis, now_ms);
    if (q->main_track.tracked.kind == CMDQ_SET_SPEED) {
        q->main_track.tracking = false;
    }
}

static void send_next(cmdq_t *q, uint32_t now_ms)
{
    if (q->write_in_progress) return;

    cmdq_slot_t *slot = next_ready_slot(q, now_ms);
    if (slot == NULL) return;
    if (needs_current_speed_first(q, &slot->cmd)) {
        send_current_speed(q, slot->cmd.priority, now_ms);
        return;
    }
    // A write that did not start stays in its slot until the next tick
    if (!start_write(q, &slot->cmd)) return;

    slot->waiting = false;
    if (is_confirmed_by_write_alone(slot->cmd.kind)) return;

    q->main_track.tracking = true;
    q->main_track.tracked = slot->cmd;
    q->main_track.tracked_attempts = slot->attempts_made + 1;
    q->main_track.tracked_deadline_ms = now_ms + CONFIRM_TIMEOUT_MS;
}
