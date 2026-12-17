#include "cmd_queue.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CONFIRM_TIMEOUT_MS 6000
#define SPEED_TOLERANCE_KMH 0.15f
#define STOPPED_SPEED_KMH 0.05f
#define NORMAL_MAX_ATTEMPTS 2
#define LOG_TEXT_SIZE 64

static void send_next(cmdq_t *q, uint32_t now_ms);
static void retry_or_give_up(cmdq_t *q);

void cmdq_init(cmdq_t *q, const cmdq_io_t *io)
{
    memset(q, 0, sizeof(*q));
    q->io = *io;
}

void cmdq_reset(cmdq_t *q)
{
    cmdq_io_t io = q->io;
    cmdq_init(q, &io);
}

void cmdq_cancel_pending(cmdq_t *q)
{
    bool write_in_progress = q->write_in_progress;
    cmdq_reset(q);
    q->write_in_progress = write_in_progress;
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
    return q->safety_slot.waiting || (q->tracking && q->tracked.priority == CMDQ_SAFETY);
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

static bool is_confirmed_by_telemetry(const cmdq_t *q, float speed_kmh, uint16_t elapsed_s)
{
    if (q->tracked.kind == CMDQ_SET_SPEED) {
        return fabsf(speed_kmh - q->tracked.speed_kmh) <= SPEED_TOLERANCE_KMH;
    }
    return speed_kmh <= STOPPED_SPEED_KMH &&
           q->has_previous_elapsed && elapsed_s == q->previous_elapsed_s;
}

void cmdq_on_telemetry(cmdq_t *q, float speed_kmh, uint16_t elapsed_s, uint32_t now_ms)
{
    (void)now_ms;
    if (q->tracking && is_confirmed_by_telemetry(q, speed_kmh, elapsed_s)) {
        q->tracking = false;
    }
    q->has_previous_elapsed = true;
    q->previous_elapsed_s = elapsed_s;
}

void cmdq_tick(cmdq_t *q, uint32_t now_ms)
{
    // Signed difference keeps the deadline check valid across the uint32 ms wrap
    if (q->tracking && (int32_t)(now_ms - q->tracked_deadline_ms) >= 0) {
        q->tracking = false;
        retry_or_give_up(q);
    }
    send_next(q, now_ms);
}

static void retry_or_give_up(cmdq_t *q)
{
    if (q->tracked.priority == CMDQ_SAFETY) {
        if (!q->safety_slot.waiting) {
            fill_slot(&q->safety_slot, q->tracked, q->tracked_attempts);
        }
        return;
    }
    if (q->tracked_attempts >= NORMAL_MAX_ATTEMPTS) {
        char text[LOG_TEXT_SIZE];
        snprintf(text, sizeof(text), "Bieżnia nie przyjęła prędkości %.1f km/h",
                 (double)q->tracked.speed_kmh);
        q->io.log('W', text, q->io.ctx);
        return;
    }
    // A waiting safety command already dropped normal ones; a retry must not follow it
    if (!q->speed_slot.waiting && !q->safety_slot.waiting) {
        fill_slot(&q->speed_slot, q->tracked, q->tracked_attempts);
    }
}

static cmdq_slot_t *next_waiting_slot(cmdq_t *q)
{
    if (q->safety_slot.waiting) return &q->safety_slot;
    if (q->speed_slot.waiting) return &q->speed_slot;
    if (q->other_slot.waiting) return &q->other_slot;
    return NULL;
}

static bool is_confirmed_by_write_alone(cmdq_kind_t kind)
{
    return kind == CMDQ_SET_INCLINE || kind == CMDQ_START;
}

static void send_next(cmdq_t *q, uint32_t now_ms)
{
    if (q->write_in_progress) return;

    cmdq_slot_t *slot = next_waiting_slot(q);
    if (slot == NULL) return;
    // A write that did not start stays in its slot until the next tick
    if (!q->io.write(&slot->cmd, q->io.ctx)) return;

    slot->waiting = false;
    q->write_in_progress = true;
    if (is_confirmed_by_write_alone(slot->cmd.kind)) return;

    q->tracking = true;
    q->tracked = slot->cmd;
    q->tracked_attempts = slot->attempts_made + 1;
    q->tracked_deadline_ms = now_ms + CONFIRM_TIMEOUT_MS;
}
