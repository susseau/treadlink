#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "cmdq_axis.h"

// Queue of treadmill Control Point commands: one write at a time, safety
// commands first, speed, stop and incline confirmed by telemetry and retried when
// the treadmill does not follow. No ESP-IDF dependency; the caller passes time in ms.

typedef enum { CMDQ_NORMAL = 0, CMDQ_SAFETY = 1 } cmdq_priority_t;
typedef enum { CMDQ_SET_SPEED, CMDQ_STOP, CMDQ_SET_INCLINE, CMDQ_START } cmdq_kind_t;

typedef struct {
    cmdq_kind_t kind;
    cmdq_priority_t priority;
    float speed_kmh;        // CMDQ_SET_SPEED
    int16_t incline_01pct;  // CMDQ_SET_INCLINE
} cmdq_command_t;

typedef struct {
    bool (*write)(const cmdq_command_t *cmd, void *ctx);  // starts one CP write; false = not started
    void (*log)(char level, const char *text, void *ctx);
    void *ctx;
} cmdq_io_t;

typedef struct {
    bool waiting;
    cmdq_command_t cmd;
    uint8_t attempts_made;
} cmdq_slot_t;

// A sent command waiting for telemetry to confirm it
typedef struct {
    bool tracking;
    cmdq_command_t tracked;
    uint8_t tracked_attempts;
    uint32_t tracked_deadline_ms;
} cmdq_track_t;

typedef struct {
    float speed_kmh;
    bool belt_stopped;      // confirms a stop on its own
    bool has_incline;       // false: incline_01pct is unknown, not 0
    int16_t incline_01pct;
} cmdq_telemetry_t;

// Fields are private to cmd_queue.c; the type is public only for static allocation.
typedef struct {
    cmdq_io_t io;
    cmdq_slot_t safety_slot;
    cmdq_slot_t speed_slot;
    cmdq_slot_t other_slot;
    bool write_in_progress;
    cmdq_track_t main_track;     // speed or stop
    cmdq_track_t incline_track;
    cmdq_axis_t speed_axis;
    cmdq_axis_t incline_axis;
    bool belt_moving;
} cmdq_t;

void cmdq_init(cmdq_t *q, const cmdq_io_t *io);
// A normal speed is dropped (logged W) while a safety command waits or is
// unconfirmed; the caller is not told. Repeating an unconfirmed normal speed keeps its
// count of failed attempts, so the warning still comes
void cmdq_push(cmdq_t *q, cmdq_command_t cmd, uint32_t now_ms);
// The write started by io.write finished (with any result)
void cmdq_on_write_done(cmdq_t *q, uint32_t now_ms);
// Confirms speed, stop and incline. After Stop the treadmill keeps reporting the last speed,
// so belt_stopped is enough to confirm it
void cmdq_on_telemetry(cmdq_t *q, const cmdq_telemetry_t *telemetry);
void cmdq_tick(cmdq_t *q, uint32_t now_ms);
// Drops waiting commands, the write in progress and the retries of sent commands;
// for a lost connection, where the write in progress never reports write_done.
// The last speed and incline targets stay, because the treadmill remembers them across the connection
void cmdq_reset(cmdq_t *q);
// Like cmdq_reset, but the write in progress still blocks sending until its write_done
// and the last targets stay together with the telemetry they are compared to
void cmdq_cancel_pending(cmdq_t *q);
