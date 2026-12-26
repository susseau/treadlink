#include "ftms_cp.h"
#include <stdio.h>
#include <string.h>

#define OP_REQUEST_CONTROL 0x00
#define OP_SET_TARGET_SPEED 0x02
#define OP_SET_TARGET_INCLINE 0x03
#define OP_START_RESUME 0x07
#define OP_STOP_PAUSE 0x08
#define STOP_PAUSE_PARAM_STOP 0x01
#define RESPONSE_CODE 0x80
#define RESPONSE_MIN_LEN 3
#define OP_INDEX 1
#define RESULT_INDEX 2
#define RESULT_SUCCESS 0x01
// Runr-S answers Set Speed with this code and still changes speed; cmd_queue confirms by telemetry
#define RESULT_SPEED_IGNORED 0x04
#define LOG_TEXT_SIZE 96
#define LOG_BYTES_MAX 8
// "XX" per byte, a space between bytes, the terminating zero
#define HEX_TEXT_SIZE (LOG_BYTES_MAX * 3)

static ftms_cp_frame_t frame_with_u16(uint8_t op, uint16_t value)
{
    return (ftms_cp_frame_t){ .bytes = { op, value & 0xFF, value >> 8 }, .len = 3 };
}

ftms_cp_frame_t ftms_cp_encode_speed(uint16_t speed_units)
{
    return frame_with_u16(OP_SET_TARGET_SPEED, speed_units);
}

ftms_cp_frame_t ftms_cp_encode_incline(int16_t incline_01pct)
{
    return frame_with_u16(OP_SET_TARGET_INCLINE, (uint16_t)incline_01pct);
}

ftms_cp_frame_t ftms_cp_encode_start(void)
{
    return (ftms_cp_frame_t){ .bytes = { OP_START_RESUME }, .len = 1 };
}

ftms_cp_frame_t ftms_cp_encode_stop(void)
{
    return (ftms_cp_frame_t){ .bytes = { OP_STOP_PAUSE, STOP_PAUSE_PARAM_STOP }, .len = 2 };
}

// Each failure kind gets one warning per connection
typedef enum {
    FAILURE_WRITE = 1 << 0,
    FAILURE_REFUSED = 1 << 1,
    FAILURE_NO_ANSWER = 1 << 2,
} failure_t;

void ftms_cp_init(ftms_cp_t *cp, const ftms_cp_io_t *io)
{
    memset(cp, 0, sizeof(*cp));
    cp->io = *io;
}

static void forget_attempts(ftms_cp_t *cp)
{
    cp->request_in_flight = false;
    cp->attempts = 0;
    cp->logged_failures = 0;
    cp->retry_delay_ms = 0;
    cp->next_retry_delay_ms = FTMS_CP_RETRY_INITIAL_MS;
}

static void warn_once(ftms_cp_t *cp, failure_t kind, const char *text)
{
    if (cp->logged_failures & kind) {
        return;
    }
    cp->logged_failures |= kind;
    cp->io.log('W', text, cp->io.ctx);
}

// The attempt failed: wait the current delay, double the next one up to the maximum
static void deny(ftms_cp_t *cp, uint32_t now_ms)
{
    cp->control = FTMS_CP_DENIED;
    cp->denied_since_ms = now_ms;
    cp->retry_delay_ms = cp->next_retry_delay_ms;
    cp->next_retry_delay_ms = cp->retry_delay_ms * 2 > FTMS_CP_RETRY_MAX_MS
                                  ? FTMS_CP_RETRY_MAX_MS
                                  : cp->retry_delay_ms * 2;
}

static void deny_write_failed(ftms_cp_t *cp, uint32_t now_ms)
{
    deny(cp, now_ms);
    warn_once(cp, FAILURE_WRITE, "Request Control write failed, retrying");
}

static void send_request(ftms_cp_t *cp, uint32_t now_ms)
{
    const ftms_cp_frame_t request = { .bytes = { OP_REQUEST_CONTROL }, .len = 1 };
    cp->attempts++;
    if (!cp->io.write(&request, cp->io.ctx)) {
        deny_write_failed(cp, now_ms);
        return;
    }
    cp->control = FTMS_CP_REQUESTING;
    cp->request_in_flight = true;
}

void ftms_cp_on_ready(ftms_cp_t *cp, uint32_t now_ms)
{
    forget_attempts(cp);
    send_request(cp, now_ms);
}

// Unsigned difference stays correct when the ms clock wraps
static bool elapsed(uint32_t since_ms, uint32_t delay_ms, uint32_t now_ms)
{
    return now_ms - since_ms >= delay_ms;
}

// A zero long after the previous one is a new self-test, not the old series going on
static bool zero_range_starts_series(const ftms_cp_t *cp, uint32_t now_ms)
{
    return !cp->zero_range_series || now_ms - cp->zero_range_last_ms > FTMS_CP_ZERO_RANGE_MAX_MS;
}

static void start_zero_range_series(ftms_cp_t *cp, uint32_t now_ms)
{
    cp->zero_range_series = true;
    cp->zero_range_series_since_ms = now_ms;
    cp->zero_range_give_up_logged = false;
    cp->io.log('W', "Treadmill in self-test (speed range 0), reconnecting", cp->io.ctx);
}

static void give_up_on_zero_range(ftms_cp_t *cp, uint32_t now_ms)
{
    if (!cp->zero_range_give_up_logged) {
        cp->zero_range_give_up_logged = true;
        cp->io.log('W', "Treadmill speed range still 0, taking control anyway", cp->io.ctx);
    }
    ftms_cp_on_ready(cp, now_ms);
}

static void on_zero_speed_range(ftms_cp_t *cp, uint32_t now_ms)
{
    if (zero_range_starts_series(cp, now_ms)) {
        start_zero_range_series(cp, now_ms);
    }
    cp->zero_range_last_ms = now_ms;
    if (elapsed(cp->zero_range_series_since_ms, FTMS_CP_ZERO_RANGE_MAX_MS, now_ms)) {
        give_up_on_zero_range(cp, now_ms);
        return;
    }
    cp->control = FTMS_CP_UNSUPPORTED;
    cp->link_close_pending = true;
    cp->link_held_since_ms = now_ms;
}

void ftms_cp_on_speed_range(ftms_cp_t *cp, uint16_t max, uint32_t now_ms)
{
    if (max == 0) {
        on_zero_speed_range(cp, now_ms);
        return;
    }
    cp->zero_range_series = false;
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Treadmill max speed %u", max);
    cp->io.log('I', text, cp->io.ctx);
    ftms_cp_on_ready(cp, now_ms);
}

void ftms_cp_on_missing(ftms_cp_t *cp)
{
    cp->control = FTMS_CP_UNSUPPORTED;
}

void ftms_cp_on_command_sent(ftms_cp_t *cp, const ftms_cp_frame_t *frame)
{
    cp->last_command = *frame;
}

bool ftms_cp_on_write_done(ftms_cp_t *cp, bool ok, uint32_t now_ms)
{
    if (!cp->request_in_flight) {
        return false;
    }
    cp->request_in_flight = false;
    // An answer that came before this callback already decided the attempt
    if (cp->control != FTMS_CP_REQUESTING) {
        return true;
    }
    if (ok) {
        cp->answer_wait_since_ms = now_ms;
    } else {
        deny_write_failed(cp, now_ms);
    }
    return true;
}

typedef struct {
    char text[HEX_TEXT_SIZE];
} hex_text_t;

static hex_text_t hex_text(const uint8_t *bytes, size_t len)
{
    hex_text_t hex = { .text = "" };
    size_t shown = len < LOG_BYTES_MAX ? len : LOG_BYTES_MAX;
    size_t used = 0;
    for (size_t i = 0; i < shown; i++) {
        used += snprintf(hex.text + used, sizeof(hex.text) - used, "%s%02X", i == 0 ? "" : " ", bytes[i]);
    }
    return hex;
}

static void grant(ftms_cp_t *cp, ftms_cp_indication_t answer)
{
    cp->control = FTMS_CP_GRANTED;
    hex_text_t answer_hex = hex_text(answer.data, answer.len);
    char text[LOG_TEXT_SIZE];
    if (cp->attempts <= 1) {
        snprintf(text, sizeof(text), "Treadmill control granted [%s]", answer_hex.text);
    } else {
        snprintf(text, sizeof(text), "Treadmill control granted after %u attempts [%s]",
                 cp->attempts, answer_hex.text);
    }
    cp->io.log('I', text, cp->io.ctx);
}

// The answer has no attempt id: in REQUESTING it decides the current attempt, even when
// it is the late answer to the previous one
static void on_control_answer(ftms_cp_t *cp, ftms_cp_indication_t answer, uint32_t now_ms)
{
    if (cp->control != FTMS_CP_REQUESTING) {
        return;
    }
    if (answer.data[RESULT_INDEX] == RESULT_SUCCESS) {
        grant(cp, answer);
        return;
    }
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Treadmill refused control [%s], retrying",
             hex_text(answer.data, answer.len).text);
    deny(cp, now_ms);
    warn_once(cp, FAILURE_REFUSED, text);
}

static void on_command_answer(const ftms_cp_t *cp, ftms_cp_indication_t answer)
{
    uint8_t result = answer.data[RESULT_INDEX];
    if (result == RESULT_SUCCESS) {
        return;
    }
    if (answer.data[OP_INDEX] == OP_SET_TARGET_SPEED && result == RESULT_SPEED_IGNORED) {
        return;
    }
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Treadmill rejected [%s]: [%s]",
             hex_text(cp->last_command.bytes, cp->last_command.len).text,
             hex_text(answer.data, answer.len).text);
    cp->io.log('W', text, cp->io.ctx);
}

void ftms_cp_on_indication(ftms_cp_t *cp, ftms_cp_indication_t ind, uint32_t now_ms)
{
    if (ind.len < RESPONSE_MIN_LEN || ind.data[0] != RESPONSE_CODE) {
        return;
    }
    if (ind.data[OP_INDEX] == OP_REQUEST_CONTROL) {
        on_control_answer(cp, ind, now_ms);
    } else {
        on_command_answer(cp, ind);
    }
}

static void close_held_link(ftms_cp_t *cp, uint32_t now_ms)
{
    cp->link_close_pending = false;
    if (cp->io.close_link(cp->io.ctx)) {
        return;
    }
    cp->io.log('E', "Treadmill link close failed, taking control anyway", cp->io.ctx);
    ftms_cp_on_ready(cp, now_ms);
}

void ftms_cp_tick(ftms_cp_t *cp, uint32_t now_ms)
{
    if (cp->link_close_pending) {
        if (elapsed(cp->link_held_since_ms, FTMS_CP_ZERO_RANGE_HOLD_MS, now_ms)) {
            close_held_link(cp, now_ms);
        }
        return;
    }
    // The answer timeout and the retry start only after the write callback
    if (cp->request_in_flight) {
        return;
    }
    if (cp->control == FTMS_CP_DENIED && elapsed(cp->denied_since_ms, cp->retry_delay_ms, now_ms)) {
        send_request(cp, now_ms);
    } else if (cp->control == FTMS_CP_REQUESTING &&
               elapsed(cp->answer_wait_since_ms, FTMS_CP_ANSWER_TIMEOUT_MS, now_ms)) {
        deny(cp, now_ms);
        warn_once(cp, FAILURE_NO_ANSWER, "Treadmill did not answer Request Control, retrying");
    }
}

void ftms_cp_reset(ftms_cp_t *cp)
{
    cp->control = FTMS_CP_UNSUPPORTED;
    cp->link_close_pending = false;
    cp->last_command = (ftms_cp_frame_t){ 0 };
    forget_attempts(cp);
}

ftms_cp_control_t ftms_cp_control(const ftms_cp_t *cp)
{
    return cp->control;
}

ftms_cp_status_t ftms_cp_status(const ftms_cp_t *cp, uint32_t now_ms)
{
    ftms_cp_status_t status = { .control = cp->control, .retry_in_ms = 0 };
    if (cp->control == FTMS_CP_DENIED && !elapsed(cp->denied_since_ms, cp->retry_delay_ms, now_ms)) {
        status.retry_in_ms = cp->retry_delay_ms - (now_ms - cp->denied_since_ms);
    }
    return status;
}
