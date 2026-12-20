#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "ftms_cp.h"

#define MAX_RECORDED 8
#define LOG_TEXT_SIZE 96

static ftms_cp_t cp;
static ftms_cp_frame_t writes[MAX_RECORDED];
static int write_count;
static int failing_writes_left;
static char log_levels[MAX_RECORDED];
static char log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
static int log_count;

static bool fake_write(const ftms_cp_frame_t *frame, void *ctx)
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

static void fake_log(char level, const char *text, void *ctx)
{
    (void)ctx;
    if (log_count < MAX_RECORDED) {
        log_levels[log_count] = level;
        snprintf(log_texts[log_count], LOG_TEXT_SIZE, "%s", text);
    }
    log_count++;
}

static const ftms_cp_io_t fake_io = { .write = fake_write, .log = fake_log, .ctx = NULL };

void setUp(void)
{
    memset(writes, 0, sizeof(writes));
    write_count = 0;
    failing_writes_left = 0;
    log_count = 0;
    ftms_cp_init(&cp, &fake_io);
}

void tearDown(void) {}

static void indicate(const uint8_t *data, size_t len, uint32_t now_ms)
{
    ftms_cp_on_indication(&cp, (ftms_cp_indication_t){ .data = data, .len = len }, now_ms);
}

static void indicate_grant(uint32_t now_ms)
{
    static const uint8_t grant[] = { 0x80, 0x00, 0x01 };
    indicate(grant, sizeof(grant), now_ms);
}

// Request Control sent, its write finished, the treadmill granted; the log starts empty
static void grant_control(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, true, 5);
    indicate_grant(10);
    log_count = 0;
}

static void assert_frame(const uint8_t *expected, uint8_t expected_len, ftms_cp_frame_t frame)
{
    TEST_ASSERT_EQUAL_UINT8(expected_len, frame.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame.bytes, expected_len);
}

static void test_encode_speed_kmh(void)
{
    static const uint8_t expected[] = { 0x02, 0x5E, 0x01 };
    assert_frame(expected, 3, ftms_cp_encode_speed(350));
}

// 3.5 km/h = 2.17 mph, converted by hand
static void test_encode_speed_mph(void)
{
    static const uint8_t expected[] = { 0x02, 0xD9, 0x00 };
    assert_frame(expected, 3, ftms_cp_encode_speed(217));
}

static void test_encode_incline_negative(void)
{
    static const uint8_t expected[] = { 0x03, 0xF1, 0xFF };
    assert_frame(expected, 3, ftms_cp_encode_incline(-15));
}

static void test_encode_start(void)
{
    static const uint8_t expected[] = { 0x07 };
    assert_frame(expected, 1, ftms_cp_encode_start());
}

static void test_encode_stop(void)
{
    static const uint8_t expected[] = { 0x08, 0x01 };
    assert_frame(expected, 2, ftms_cp_encode_stop());
}

static void test_ready_sends_request_control(void)
{
    static const uint8_t expected[] = { 0x00 };

    ftms_cp_on_ready(&cp, 0);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_frame(expected, 1, writes[0]);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_ready_without_control_point_is_unsupported(void)
{
    ftms_cp_on_missing(&cp);

    TEST_ASSERT_EQUAL_INT(0, write_count);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));
}

static void test_success_response_grants_control(void)
{
    ftms_cp_on_ready(&cp, 0);
    indicate_grant(10);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('I', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Treadmill control granted", log_texts[0]);
}

static void test_refusal_denies_control(void)
{
    static const uint8_t refusal[] = { 0x80, 0x00, 0x05 };

    ftms_cp_on_ready(&cp, 0);
    indicate(refusal, sizeof(refusal), 10);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));
}

// Runr-S answers Set Speed with 0x04; telemetry in cmd_queue confirms the speed
static void test_speed_error_response_keeps_control(void)
{
    static const uint8_t response[] = { 0x80, 0x02, 0x04, 0x5E, 0x01 };
    grant_control();

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_rejected_command_logs_warning(void)
{
    static const uint8_t response[] = { 0x80, 0x08, 0x05 };
    grant_control();

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Treadmill rejected command 0x08 (result 0x05)", log_texts[0]);
}

static void test_speed_other_error_logs_warning(void)
{
    static const uint8_t response[] = { 0x80, 0x02, 0x03 };
    grant_control();

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Treadmill rejected command 0x02 (result 0x03)", log_texts[0]);
}

static void test_short_indication_is_ignored(void)
{
    static const uint8_t response[] = { 0x80, 0x00 };

    ftms_cp_on_ready(&cp, 0);
    indicate(response, sizeof(response), 10);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_request_write_done_is_consumed(void)
{
    ftms_cp_on_ready(&cp, 0);

    TEST_ASSERT_TRUE(ftms_cp_on_write_done(&cp, true, 10));
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_command_write_done_is_passed_on(void)
{
    grant_control();

    TEST_ASSERT_FALSE(ftms_cp_on_write_done(&cp, true, 10));
}

static void test_failed_request_write_denies_control(void)
{
    ftms_cp_on_ready(&cp, 0);

    TEST_ASSERT_TRUE(ftms_cp_on_write_done(&cp, false, 10));
    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));
}

static void test_request_not_started_denies_control(void)
{
    failing_writes_left = 1;

    ftms_cp_on_ready(&cp, 0);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));
}

static void test_reset_forgets_control(void)
{
    grant_control();

    ftms_cp_reset(&cp);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));
    TEST_ASSERT_FALSE(ftms_cp_on_write_done(&cp, true, 100));
}

static void test_grant_without_request_is_ignored(void)
{
    indicate_grant(10);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));

    setUp();
    ftms_cp_on_missing(&cp);
    indicate_grant(10);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));

    setUp();
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_reset(&cp);
    indicate_grant(10);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));

    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_repeated_grant_is_ignored(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, true, 5);
    indicate_grant(10);

    indicate_grant(20);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_STRING("Treadmill control granted", log_texts[0]);
}

// The answer may come before the write callback; the first result decides the attempt
static void test_grant_before_write_done(void)
{
    ftms_cp_on_ready(&cp, 0);
    indicate_grant(10);

    TEST_ASSERT_TRUE(ftms_cp_on_write_done(&cp, false, 20));
    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('I', log_levels[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_encode_speed_kmh);
    RUN_TEST(test_encode_speed_mph);
    RUN_TEST(test_encode_incline_negative);
    RUN_TEST(test_encode_start);
    RUN_TEST(test_encode_stop);
    RUN_TEST(test_ready_sends_request_control);
    RUN_TEST(test_ready_without_control_point_is_unsupported);
    RUN_TEST(test_success_response_grants_control);
    RUN_TEST(test_refusal_denies_control);
    RUN_TEST(test_speed_error_response_keeps_control);
    RUN_TEST(test_rejected_command_logs_warning);
    RUN_TEST(test_speed_other_error_logs_warning);
    RUN_TEST(test_short_indication_is_ignored);
    RUN_TEST(test_request_write_done_is_consumed);
    RUN_TEST(test_command_write_done_is_passed_on);
    RUN_TEST(test_failed_request_write_denies_control);
    RUN_TEST(test_request_not_started_denies_control);
    RUN_TEST(test_reset_forgets_control);
    RUN_TEST(test_grant_without_request_is_ignored);
    RUN_TEST(test_repeated_grant_is_ignored);
    RUN_TEST(test_grant_before_write_done);
    return UNITY_END();
}
