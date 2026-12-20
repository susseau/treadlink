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
#define RESULT_SUCCESS 0x01
// Runr-S answers Set Speed with this code and still changes speed; cmd_queue confirms by telemetry
#define RESULT_SPEED_IGNORED 0x04
#define LOG_TEXT_SIZE 64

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

void ftms_cp_init(ftms_cp_t *cp, const ftms_cp_io_t *io)
{
    memset(cp, 0, sizeof(*cp));
    cp->io = *io;
}

void ftms_cp_on_ready(ftms_cp_t *cp, uint32_t now_ms)
{
    (void)now_ms;
    const ftms_cp_frame_t request = { .bytes = { OP_REQUEST_CONTROL }, .len = 1 };
    if (!cp->io.write(&request, cp->io.ctx)) {
        cp->control = FTMS_CP_DENIED;
        return;
    }
    cp->control = FTMS_CP_REQUESTING;
    cp->request_in_flight = true;
}

void ftms_cp_on_missing(ftms_cp_t *cp)
{
    cp->control = FTMS_CP_UNSUPPORTED;
}

bool ftms_cp_on_write_done(ftms_cp_t *cp, bool ok, uint32_t now_ms)
{
    (void)now_ms;
    if (!cp->request_in_flight) {
        return false;
    }
    cp->request_in_flight = false;
    // An answer that came before this callback already decided the attempt
    if (!ok && cp->control == FTMS_CP_REQUESTING) {
        cp->control = FTMS_CP_DENIED;
    }
    return true;
}

static void on_control_answer(ftms_cp_t *cp, uint8_t result)
{
    if (cp->control != FTMS_CP_REQUESTING) {
        return;
    }
    if (result != RESULT_SUCCESS) {
        cp->control = FTMS_CP_DENIED;
        return;
    }
    cp->control = FTMS_CP_GRANTED;
    cp->io.log('I', "Treadmill control granted", cp->io.ctx);
}

static void on_command_answer(const ftms_cp_t *cp, uint8_t op, uint8_t result)
{
    if (result == RESULT_SUCCESS) {
        return;
    }
    if (op == OP_SET_TARGET_SPEED && result == RESULT_SPEED_IGNORED) {
        return;
    }
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Treadmill rejected command 0x%02X (result 0x%02X)", op, result);
    cp->io.log('W', text, cp->io.ctx);
}

void ftms_cp_on_indication(ftms_cp_t *cp, ftms_cp_indication_t ind, uint32_t now_ms)
{
    (void)now_ms;
    if (ind.len < RESPONSE_MIN_LEN || ind.data[0] != RESPONSE_CODE) {
        return;
    }
    uint8_t op = ind.data[1];
    uint8_t result = ind.data[2];
    if (op == OP_REQUEST_CONTROL) {
        on_control_answer(cp, result);
    } else {
        on_command_answer(cp, op, result);
    }
}

void ftms_cp_reset(ftms_cp_t *cp)
{
    cp->control = FTMS_CP_UNSUPPORTED;
    cp->request_in_flight = false;
}

ftms_cp_control_t ftms_cp_control(const ftms_cp_t *cp)
{
    return cp->control;
}
