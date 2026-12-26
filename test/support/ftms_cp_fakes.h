#pragma once

// Fake io of ftms_cp for its test suites: recorded writes, log entries and link closes.
// Header only: each suite is one translation unit and calls ftms_cp_fakes_reset from setUp.
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "ftms_cp.h"

#define MAX_RECORDED 32
#define LOG_TEXT_SIZE 96

static ftms_cp_t cp;
static ftms_cp_frame_t writes[MAX_RECORDED];
static int write_count;
static int failing_writes_left;
static char log_levels[MAX_RECORDED];
static char log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
static int log_count;
static int close_link_count;
static bool close_link_result;

static inline bool fake_write(const ftms_cp_frame_t *frame, void *ctx)
{
    (void)ctx;
    if (write_count < MAX_RECORDED) {
        writes[write_count] = *frame;
    }
    write_count++;
    if (failing_writes_left > 0) {
        failing_writes_left--;
        return false;
    }
    return true;
}

static inline void fake_log(char level, const char *text, void *ctx)
{
    (void)ctx;
    if (log_count < MAX_RECORDED) {
        log_levels[log_count] = level;
        snprintf(log_texts[log_count], LOG_TEXT_SIZE, "%s", text);
    }
    log_count++;
}

static inline bool fake_close_link(void *ctx)
{
    (void)ctx;
    close_link_count++;
    return close_link_result;
}

static const ftms_cp_io_t fake_io = {
    .write = fake_write,
    .log = fake_log,
    .close_link = fake_close_link,
    .ctx = NULL,
};

static inline void ftms_cp_fakes_reset(void)
{
    memset(writes, 0, sizeof(writes));
    write_count = 0;
    failing_writes_left = 0;
    log_count = 0;
    close_link_count = 0;
    close_link_result = true;
    ftms_cp_init(&cp, &fake_io);
}

static inline void assert_frame(const uint8_t *expected, uint8_t expected_len, ftms_cp_frame_t frame)
{
    TEST_ASSERT_EQUAL_UINT8(expected_len, frame.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame.bytes, expected_len);
}

static inline void assert_request_control(int index)
{
    static const uint8_t expected[] = { 0x00 };
    assert_frame(expected, 1, writes[index]);
}

static inline void assert_log(int index, char level, const char *text)
{
    TEST_ASSERT_TRUE_MESSAGE(index >= 0 && index < log_count, "log entry missing");
    TEST_ASSERT_EQUAL_CHAR(level, log_levels[index]);
    TEST_ASSERT_EQUAL_STRING(text, log_texts[index]);
}
