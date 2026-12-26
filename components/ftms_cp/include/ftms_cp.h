#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// FTMS Control Point protocol: command encoding, response handling, treadmill control
// state. No NimBLE or FreeRTOS dependency; the caller passes time in ms and sends
// the bytes.

#define FTMS_CP_FRAME_MAX 3
#define FTMS_CP_RETRY_INITIAL_MS 2000u
#define FTMS_CP_RETRY_MAX_MS     30000u
#define FTMS_CP_ANSWER_TIMEOUT_MS 5000u
// A link with speed range 0 is held this long, then closed
#define FTMS_CP_ZERO_RANGE_HOLD_MS 3000u
// A series of zero speed ranges this long stops closing the link
#define FTMS_CP_ZERO_RANGE_MAX_MS 120000u

typedef enum {
    FTMS_CP_UNSUPPORTED = 0, // no link yet or treadmill without Control Point
    FTMS_CP_REQUESTING,      // Request Control sent, no answer yet
    FTMS_CP_GRANTED,
    FTMS_CP_DENIED,          // refused, request write failed or no answer; retried later
} ftms_cp_control_t;

typedef struct {
    ftms_cp_control_t control;
    // FTMS_CP_DENIED: time to the next Request Control, else 0
    uint32_t retry_in_ms;
} ftms_cp_status_t;

typedef struct {
    uint8_t bytes[FTMS_CP_FRAME_MAX];
    uint8_t len;
} ftms_cp_frame_t;

// One Control Point indication as received
typedef struct {
    const uint8_t *data;
    size_t len;
} ftms_cp_indication_t;

typedef struct {
    // starts one Control Point write; false = write not started
    bool (*write)(const ftms_cp_frame_t *frame, void *ctx);
    void (*log)(char level, const char *text, void *ctx);
    // starts closing the treadmill link; false = closing not started
    bool (*close_link)(void *ctx);
    void *ctx;
} ftms_cp_io_t;

// Fields are private to ftms_cp.c; the type is public only for static allocation.
typedef struct {
    ftms_cp_io_t io;
    ftms_cp_control_t control;
    bool request_in_flight;
    uint32_t answer_wait_since_ms;
    uint32_t denied_since_ms;
    uint32_t retry_delay_ms;
    uint32_t next_retry_delay_ms;
    unsigned attempts;
    ftms_cp_frame_t last_command;
    uint8_t logged_failures;
    bool link_close_pending;
    uint32_t link_held_since_ms;
    // The series of zero speed ranges outlives ftms_cp_reset
    bool zero_range_series;
    uint32_t zero_range_series_since_ms;
    uint32_t zero_range_last_ms;
    bool zero_range_give_up_logged;
} ftms_cp_t;

// speed_units: 0.01 km/h or 0.01 mph, as the treadmill reports speed
ftms_cp_frame_t ftms_cp_encode_speed(uint16_t speed_units);
ftms_cp_frame_t ftms_cp_encode_incline(int16_t incline_01pct);
ftms_cp_frame_t ftms_cp_encode_start(void);
ftms_cp_frame_t ftms_cp_encode_stop(void);

void ftms_cp_init(ftms_cp_t *cp, const ftms_cp_io_t *io);
// Control Point indications are on: sends Request Control
void ftms_cp_on_ready(ftms_cp_t *cp, uint32_t now_ms);
// Supported Speed Range was read. A nonzero maximum sends Request Control. Zero means the
// treadmill connected during its self-test and would refuse every command on this link:
// no write, ftms_cp_tick closes the link after FTMS_CP_ZERO_RANGE_HOLD_MS. Zeros that
// last FTMS_CP_ZERO_RANGE_MAX_MS send Request Control anyway.
void ftms_cp_on_speed_range(ftms_cp_t *cp, uint16_t max, uint32_t now_ms);
// The treadmill has no usable Control Point: FTMS_CP_UNSUPPORTED, no writes
void ftms_cp_on_missing(ftms_cp_t *cp);
// A command (not Request Control) is about to be written; its bytes go to the log entry
// of a rejection
void ftms_cp_on_command_sent(ftms_cp_t *cp, const ftms_cp_frame_t *frame);
// A Control Point write finished; true when it was Request Control (handled here),
// false when it was a command write (the caller passes it on to cmd_queue)
bool ftms_cp_on_write_done(ftms_cp_t *cp, bool ok, uint32_t now_ms);
void ftms_cp_on_indication(ftms_cp_t *cp, ftms_cp_indication_t ind,
                           uint32_t now_ms);
// Sends the due Request Control retry and closes a link held with speed range 0;
// call periodically
void ftms_cp_tick(ftms_cp_t *cp, uint32_t now_ms);
// Link lost: back to FTMS_CP_UNSUPPORTED, forgets the request in flight, the retry,
// the last command and the pending link close
void ftms_cp_reset(ftms_cp_t *cp);
ftms_cp_control_t ftms_cp_control(const ftms_cp_t *cp);
ftms_cp_status_t ftms_cp_status(const ftms_cp_t *cp, uint32_t now_ms);
