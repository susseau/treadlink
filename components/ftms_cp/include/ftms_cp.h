#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// FTMS Control Point protocol: command encoding, response handling, treadmill control
// state. No NimBLE or FreeRTOS dependency; the caller passes time in ms and sends
// the bytes.

#define FTMS_CP_FRAME_MAX 3

typedef enum {
    FTMS_CP_UNSUPPORTED = 0, // no link yet or treadmill without Control Point
    FTMS_CP_REQUESTING,      // Request Control sent, no answer yet
    FTMS_CP_GRANTED,
    FTMS_CP_DENIED,          // refused or the request write failed
} ftms_cp_control_t;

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
    void *ctx;
} ftms_cp_io_t;

// Fields are private to ftms_cp.c; the type is public only for static allocation.
typedef struct {
    ftms_cp_io_t io;
    ftms_cp_control_t control;
    bool request_in_flight;
} ftms_cp_t;

// speed_units: 0.01 km/h or 0.01 mph, as the treadmill reports speed
ftms_cp_frame_t ftms_cp_encode_speed(uint16_t speed_units);
ftms_cp_frame_t ftms_cp_encode_incline(int16_t incline_01pct);
ftms_cp_frame_t ftms_cp_encode_start(void);
ftms_cp_frame_t ftms_cp_encode_stop(void);

void ftms_cp_init(ftms_cp_t *cp, const ftms_cp_io_t *io);
// Control Point indications are on: sends Request Control
void ftms_cp_on_ready(ftms_cp_t *cp, uint32_t now_ms);
// The treadmill has no usable Control Point: FTMS_CP_UNSUPPORTED, no writes
void ftms_cp_on_missing(ftms_cp_t *cp);
// A Control Point write finished; true when it was Request Control (handled here),
// false when it was a command write (the caller passes it on to cmd_queue)
bool ftms_cp_on_write_done(ftms_cp_t *cp, bool ok, uint32_t now_ms);
void ftms_cp_on_indication(ftms_cp_t *cp, ftms_cp_indication_t ind,
                           uint32_t now_ms);
// Link lost: back to FTMS_CP_UNSUPPORTED, forgets the request in flight
void ftms_cp_reset(ftms_cp_t *cp);
ftms_cp_control_t ftms_cp_control(const ftms_cp_t *cp);
