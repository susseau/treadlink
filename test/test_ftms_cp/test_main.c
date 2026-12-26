// FTMS Control Point protocol: frames, Request Control retries, zero speed range of the self-test, Control Point bytes in the log; setUp resets the state and the fakes, nothing else to clean up.
// Run: pio test -e native -f test_ftms_cp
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

static bool fake_close_link(void *ctx)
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

void setUp(void)
{
    memset(writes, 0, sizeof(writes));
    write_count = 0;
    failing_writes_left = 0;
    log_count = 0;
    close_link_count = 0;
    close_link_result = true;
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

static void indicate_refusal(uint32_t now_ms)
{
    static const uint8_t refusal[] = { 0x80, 0x00, 0x05 };
    indicate(refusal, sizeof(refusal), now_ms);
}

// The current Request Control write finished and the treadmill refused control
static void refuse_at(uint32_t now_ms)
{
    ftms_cp_on_write_done(&cp, true, now_ms);
    indicate_refusal(now_ms);
}

static void send_command(const uint8_t *data, uint8_t len)
{
    ftms_cp_frame_t frame = { .len = len };
    memcpy(frame.bytes, data, len);
    ftms_cp_on_command_sent(&cp, &frame);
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

static void assert_request_control(int index)
{
    static const uint8_t expected[] = { 0x00 };
    assert_frame(expected, 1, writes[index]);
}

static void assert_status(ftms_cp_control_t control, uint32_t retry_in_ms, uint32_t now_ms)
{
    ftms_cp_status_t status = ftms_cp_status(&cp, now_ms);
    TEST_ASSERT_EQUAL_INT(control, status.control);
    TEST_ASSERT_EQUAL_UINT32(retry_in_ms, status.retry_in_ms);
}

static void assert_log(int index, char level, const char *text)
{
    TEST_ASSERT_TRUE_MESSAGE(index >= 0 && index < log_count, "log entry missing");
    TEST_ASSERT_EQUAL_CHAR(level, log_levels[index]);
    TEST_ASSERT_EQUAL_STRING(text, log_texts[index]);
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
    TEST_ASSERT_EQUAL_STRING("Treadmill control granted [80 00 01]", log_texts[0]);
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
    static const uint8_t command[] = { 0x08, 0x01 };
    static const uint8_t response[] = { 0x80, 0x08, 0x05 };
    grant_control();
    send_command(command, sizeof(command));

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Treadmill rejected [08 01]: [80 08 05]", log_texts[0]);
}

static void test_rejected_speed_logs_command_and_answer_bytes(void)
{
    static const uint8_t command[] = { 0x02, 0xC8, 0x00 };
    static const uint8_t response[] = { 0x80, 0x02, 0x03 };
    grant_control();
    send_command(command, sizeof(command));

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill rejected [02 C8 00]: [80 02 03]");
}

static void test_rejected_incline_logs_answer_parameter(void)
{
    static const uint8_t command[] = { 0x03, 0x0A, 0x00 };
    static const uint8_t response[] = { 0x80, 0x03, 0x04, 0x00, 0x00 };
    grant_control();
    send_command(command, sizeof(command));

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill rejected [03 0A 00]: [80 03 04 00 00]");
}

static void test_rejection_without_sent_command_logs_empty_command(void)
{
    static const uint8_t response[] = { 0x80, 0x02, 0x03 };
    grant_control();

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill rejected []: [80 02 03]");
}

static void test_reset_forgets_last_command(void)
{
    static const uint8_t command[] = { 0x02, 0xC8, 0x00 };
    static const uint8_t response[] = { 0x80, 0x02, 0x03 };
    grant_control();
    send_command(command, sizeof(command));

    ftms_cp_reset(&cp);
    grant_control();
    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill rejected []: [80 02 03]");
}

static void test_long_answer_is_cut_to_8_bytes(void)
{
    static const uint8_t command[] = { 0x02, 0xC8, 0x00 };
    static const uint8_t response[] = { 0x80, 0x02, 0x03, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07 };
    grant_control();
    send_command(command, sizeof(command));

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill rejected [02 C8 00]: [80 02 03 01 02 03 04 05]");
}

static void test_speed_answer_04_stays_silent(void)
{
    static const uint8_t command[] = { 0x02, 0xC8, 0x00 };
    static const uint8_t response[] = { 0x80, 0x02, 0x04, 0xA0, 0x00 };
    grant_control();
    send_command(command, sizeof(command));

    indicate(response, sizeof(response), 100);

    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_grant_logs_answer_bytes(void)
{
    static const uint8_t response[] = { 0x80, 0x00, 0x01 };
    ftms_cp_on_ready(&cp, 0);

    indicate(response, sizeof(response), 10);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'I', "Treadmill control granted [80 00 01]");
}

static void test_refusal_logs_answer_bytes(void)
{
    static const uint8_t response[] = { 0x80, 0x00, 0x05 };
    ftms_cp_on_ready(&cp, 0);

    indicate(response, sizeof(response), 10);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill refused control [80 00 05], retrying");
}

static void test_long_control_answer_is_cut_to_8_bytes(void)
{
    static const uint8_t response[] = { 0x80, 0x00, 0x01, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07 };
    ftms_cp_on_ready(&cp, 0);

    indicate(response, sizeof(response), 10);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'I', "Treadmill control granted [80 00 01 01 02 03 04 05]");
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
    TEST_ASSERT_EQUAL_STRING("Treadmill control granted [80 00 01]", log_texts[0]);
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

static void test_refusal_schedules_retry_after_2s(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);

    assert_status(FTMS_CP_DENIED, 2000, 100);
}

static void test_tick_before_retry_sends_nothing(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);

    ftms_cp_tick(&cp, 2099);

    TEST_ASSERT_EQUAL_INT(1, write_count);
}

static void test_tick_at_retry_sends_request_control(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);

    ftms_cp_tick(&cp, 2100);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_request_control(1);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_retry_delay_doubles_to_30s(void)
{
    static const uint32_t expected_delays[] = { 2000, 4000, 8000, 16000, 30000, 30000 };
    uint32_t now_ms = 0;
    ftms_cp_on_ready(&cp, now_ms);

    for (int i = 0; i < 6; i++) {
        refuse_at(now_ms);
        assert_status(FTMS_CP_DENIED, expected_delays[i], now_ms);
        now_ms += expected_delays[i];
        ftms_cp_tick(&cp, now_ms);
        TEST_ASSERT_EQUAL_INT(i + 2, write_count);
    }
}

static void test_retries_without_limit(void)
{
    uint32_t now_ms = 0;
    ftms_cp_on_ready(&cp, now_ms);

    for (int i = 0; i < 20; i++) {
        refuse_at(now_ms);
        // past the due time of every delay up to the 30 s maximum
        now_ms += 30000;
        ftms_cp_tick(&cp, now_ms);
    }

    TEST_ASSERT_EQUAL_INT(21, write_count);
    assert_request_control(20);
}

static void test_failed_request_write_retries(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, false, 50);

    assert_status(FTMS_CP_DENIED, 2000, 50);
}

static void test_missing_answer_retries(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, true, 50);

    ftms_cp_tick(&cp, 5049);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));

    ftms_cp_tick(&cp, 5050);
    assert_status(FTMS_CP_DENIED, 2000, 5050);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill did not answer Request Control, retrying");
}

static void test_no_timeout_while_write_in_flight(void)
{
    ftms_cp_on_ready(&cp, 0);

    ftms_cp_tick(&cp, 60000);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, write_count);
}

static void test_refusal_before_write_done_waits_for_it(void)
{
    ftms_cp_on_ready(&cp, 0);
    indicate_refusal(10);

    ftms_cp_tick(&cp, 2010);
    TEST_ASSERT_EQUAL_INT(1, write_count);

    TEST_ASSERT_TRUE(ftms_cp_on_write_done(&cp, true, 2500));
    ftms_cp_tick(&cp, 2500);
    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_request_control(1);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_refusal_then_failed_write_counts_once(void)
{
    ftms_cp_on_ready(&cp, 0);
    indicate_refusal(10);

    TEST_ASSERT_TRUE(ftms_cp_on_write_done(&cp, false, 50));
    assert_status(FTMS_CP_DENIED, 1960, 50);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill refused control [80 00 05], retrying");

    ftms_cp_tick(&cp, 2010);
    TEST_ASSERT_EQUAL_INT(2, write_count);
}

static void test_answer_in_denied_is_ignored(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, true, 0);
    ftms_cp_tick(&cp, 5000);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));

    indicate_grant(5100);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));
    assert_status(FTMS_CP_DENIED, 1900, 5100);
    ftms_cp_tick(&cp, 7000);
    TEST_ASSERT_EQUAL_INT(2, write_count);
}

// First attempt timed out at 5000, retry sent at 7000
static void start_retry_after_missing_answer(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, true, 0);
    ftms_cp_tick(&cp, 5000);
    ftms_cp_tick(&cp, 7000);
    ftms_cp_on_write_done(&cp, true, 7000);
}

static void test_late_refusal_after_retry_start(void)
{
    start_retry_after_missing_answer();

    indicate_refusal(7100);

    assert_status(FTMS_CP_DENIED, 4000, 7100);
    ftms_cp_tick(&cp, 11099);
    TEST_ASSERT_EQUAL_INT(2, write_count);
    ftms_cp_tick(&cp, 11100);
    TEST_ASSERT_EQUAL_INT(3, write_count);
}

static void test_late_grant_after_retry_start(void)
{
    start_retry_after_missing_answer();

    indicate_grant(7100);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    assert_log(log_count - 1, 'I', "Treadmill control granted after 2 attempts [80 00 01]");
    ftms_cp_tick(&cp, 20000);
    TEST_ASSERT_EQUAL_INT(2, write_count);
}

static void test_retry_start_failure_stays_denied(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);
    failing_writes_left = 1;

    ftms_cp_tick(&cp, 2100);

    assert_status(FTMS_CP_DENIED, 4000, 2100);
    TEST_ASSERT_EQUAL_INT(2, log_count);
    assert_log(1, 'W', "Request Control write failed, retrying");
    ftms_cp_tick(&cp, 6099);
    TEST_ASSERT_EQUAL_INT(2, write_count);
    ftms_cp_tick(&cp, 6100);
    TEST_ASSERT_EQUAL_INT(3, write_count);
}

static void test_retry_survives_clock_wrap(void)
{
    ftms_cp_on_ready(&cp, 0xFFFFFC00);
    ftms_cp_on_write_done(&cp, true, 0xFFFFFC00);
    indicate_refusal(0xFFFFFC18);

    ftms_cp_tick(&cp, 0xFFFFFFFF);
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_status(FTMS_CP_DENIED, 1001, 0xFFFFFFFF);

    ftms_cp_tick(&cp, 999);
    TEST_ASSERT_EQUAL_INT(1, write_count);

    ftms_cp_tick(&cp, 1000);
    TEST_ASSERT_EQUAL_INT(2, write_count);
}

static void test_answer_timeout_survives_clock_wrap(void)
{
    ftms_cp_on_ready(&cp, 0xFFFFF000);
    ftms_cp_on_write_done(&cp, true, 0xFFFFF000);

    ftms_cp_tick(&cp, 903);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));

    ftms_cp_tick(&cp, 904);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));
}

static void test_first_refusal_logs_warning_once(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);
    ftms_cp_tick(&cp, 2100);
    refuse_at(2100);
    ftms_cp_tick(&cp, 6100);
    refuse_at(6100);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill refused control [80 00 05], retrying");
}

static void test_refusal_code_in_log(void)
{
    static const uint8_t refusal[] = { 0x80, 0x00, 0x03 };
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, true, 5);

    indicate(refusal, sizeof(refusal), 10);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill refused control [80 00 03], retrying");
}

static void test_failed_write_logs_warning(void)
{
    ftms_cp_on_ready(&cp, 0);

    ftms_cp_on_write_done(&cp, false, 10);

    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Request Control write failed, retrying");
}

static void test_each_failure_kind_logged_once(void)
{
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_on_write_done(&cp, false, 0);
    ftms_cp_tick(&cp, 2000);
    refuse_at(2000);
    ftms_cp_tick(&cp, 6000);
    ftms_cp_on_write_done(&cp, true, 6000);
    ftms_cp_tick(&cp, 11000);
    ftms_cp_tick(&cp, 19000);
    ftms_cp_on_write_done(&cp, false, 19000);
    ftms_cp_tick(&cp, 35000);
    refuse_at(35000);
    ftms_cp_tick(&cp, 65000);
    ftms_cp_on_write_done(&cp, true, 65000);
    ftms_cp_tick(&cp, 70000);

    TEST_ASSERT_EQUAL_INT(6, write_count);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(3, log_count);
    assert_log(0, 'W', "Request Control write failed, retrying");
    assert_log(1, 'W', "Treadmill refused control [80 00 05], retrying");
    assert_log(2, 'W', "Treadmill did not answer Request Control, retrying");
}

static void test_grant_after_refusals_logs_attempts(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);
    ftms_cp_tick(&cp, 2100);
    refuse_at(2100);
    ftms_cp_tick(&cp, 6100);
    ftms_cp_on_write_done(&cp, true, 6100);

    indicate_grant(6200);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    assert_log(log_count - 1, 'I', "Treadmill control granted after 3 attempts [80 00 01]");
}

static void test_not_started_write_counts_as_attempt(void)
{
    failing_writes_left = 1;
    ftms_cp_on_ready(&cp, 0);
    ftms_cp_tick(&cp, 2000);
    ftms_cp_on_write_done(&cp, true, 2000);

    indicate_grant(2100);

    TEST_ASSERT_EQUAL_INT(FTMS_CP_GRANTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(2, log_count);
    assert_log(0, 'W', "Request Control write failed, retrying");
    assert_log(1, 'I', "Treadmill control granted after 2 attempts [80 00 01]");
}

static void test_reset_stops_retries(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);

    ftms_cp_reset(&cp);
    ftms_cp_tick(&cp, 60000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_status(FTMS_CP_UNSUPPORTED, 0, 60000);
}

static void test_reset_restarts_backoff(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);
    ftms_cp_tick(&cp, 2100);
    refuse_at(2100);
    ftms_cp_tick(&cp, 6100);
    refuse_at(6100);

    ftms_cp_reset(&cp);
    ftms_cp_on_ready(&cp, 20000);
    refuse_at(20100);

    assert_status(FTMS_CP_DENIED, 2000, 20100);
}

static void test_status_retry_counts_down(void)
{
    ftms_cp_on_ready(&cp, 0);
    refuse_at(100);

    TEST_ASSERT_EQUAL_UINT32(500, ftms_cp_status(&cp, 1600).retry_in_ms);
    TEST_ASSERT_EQUAL_UINT32(0, ftms_cp_status(&cp, 2500).retry_in_ms);
}

static void test_granted_status_has_no_retry(void)
{
    grant_control();

    assert_status(FTMS_CP_GRANTED, 0, 100);
}

static int count_log(const char *text)
{
    int count = 0;
    for (int i = 0; i < log_count; i++) {
        if (strcmp(log_texts[i], text) == 0) {
            count++;
        }
    }
    return count;
}

static void test_nonzero_speed_range_requests_control(void)
{
    ftms_cp_on_speed_range(&cp, 1600, 0);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'I', "Treadmill max speed 1600");
    ftms_cp_tick(&cp, 3000);
    TEST_ASSERT_EQUAL_INT(0, close_link_count);
}

static void test_zero_speed_range_waits_without_request(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);

    TEST_ASSERT_EQUAL_INT(0, write_count);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(0, close_link_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill in self-test (speed range 0), reconnecting");
}

static void test_zero_speed_range_closes_link_after_3s(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);

    ftms_cp_tick(&cp, 2999);
    TEST_ASSERT_EQUAL_INT(0, close_link_count);

    ftms_cp_tick(&cp, 3000);
    TEST_ASSERT_EQUAL_INT(1, close_link_count);

    ftms_cp_tick(&cp, 3500);
    TEST_ASSERT_EQUAL_INT(1, close_link_count);
    TEST_ASSERT_EQUAL_INT(0, write_count);
}

static void test_reset_during_hold_cancels_close(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);

    ftms_cp_reset(&cp);
    ftms_cp_tick(&cp, 3000);

    TEST_ASSERT_EQUAL_INT(0, close_link_count);
}

static void test_failed_close_requests_control(void)
{
    close_link_result = false;
    ftms_cp_on_speed_range(&cp, 0, 0);

    ftms_cp_tick(&cp, 3000);

    TEST_ASSERT_EQUAL_INT(2, log_count);
    assert_log(1, 'E', "Treadmill link close failed, taking control anyway");
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_zero_speed_range_logs_once_per_series(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 4000);

    TEST_ASSERT_EQUAL_INT(0, write_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
}

static void test_nonzero_range_after_zero_starts_new_series(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 1600, 4000);
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 8000);

    TEST_ASSERT_EQUAL_INT(
        2, count_log("Treadmill in self-test (speed range 0), reconnecting"));
}

// The treadmill reported a zero range for 120 s, so the last zero requested control
static void give_up_on_zero_speed_range(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 119999);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 120000);
}

static void test_zero_speed_range_gives_up_after_120s(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 119999);
    TEST_ASSERT_EQUAL_INT(0, write_count);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 120000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(2, log_count);
    assert_log(1, 'W', "Treadmill speed range still 0, taking control anyway");
}

static void test_zero_speed_range_after_giving_up_requests_control(void)
{
    give_up_on_zero_speed_range();
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 125000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_request_control(1);
    TEST_ASSERT_EQUAL_INT(2, log_count);
}

static void test_zero_long_after_previous_zero_starts_new_series(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 120000);
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 3600000);
    ftms_cp_tick(&cp, 3603000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(3, log_count);
    assert_log(2, 'W', "Treadmill in self-test (speed range 0), reconnecting");
    TEST_ASSERT_EQUAL_INT(1, close_link_count);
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
    RUN_TEST(test_rejected_speed_logs_command_and_answer_bytes);
    RUN_TEST(test_rejected_incline_logs_answer_parameter);
    RUN_TEST(test_rejection_without_sent_command_logs_empty_command);
    RUN_TEST(test_reset_forgets_last_command);
    RUN_TEST(test_long_answer_is_cut_to_8_bytes);
    RUN_TEST(test_speed_answer_04_stays_silent);
    RUN_TEST(test_grant_logs_answer_bytes);
    RUN_TEST(test_refusal_logs_answer_bytes);
    RUN_TEST(test_long_control_answer_is_cut_to_8_bytes);
    RUN_TEST(test_short_indication_is_ignored);
    RUN_TEST(test_request_write_done_is_consumed);
    RUN_TEST(test_command_write_done_is_passed_on);
    RUN_TEST(test_failed_request_write_denies_control);
    RUN_TEST(test_request_not_started_denies_control);
    RUN_TEST(test_reset_forgets_control);
    RUN_TEST(test_grant_without_request_is_ignored);
    RUN_TEST(test_repeated_grant_is_ignored);
    RUN_TEST(test_grant_before_write_done);
    RUN_TEST(test_refusal_schedules_retry_after_2s);
    RUN_TEST(test_tick_before_retry_sends_nothing);
    RUN_TEST(test_tick_at_retry_sends_request_control);
    RUN_TEST(test_retry_delay_doubles_to_30s);
    RUN_TEST(test_retries_without_limit);
    RUN_TEST(test_failed_request_write_retries);
    RUN_TEST(test_missing_answer_retries);
    RUN_TEST(test_no_timeout_while_write_in_flight);
    RUN_TEST(test_refusal_before_write_done_waits_for_it);
    RUN_TEST(test_refusal_then_failed_write_counts_once);
    RUN_TEST(test_answer_in_denied_is_ignored);
    RUN_TEST(test_late_refusal_after_retry_start);
    RUN_TEST(test_late_grant_after_retry_start);
    RUN_TEST(test_retry_start_failure_stays_denied);
    RUN_TEST(test_retry_survives_clock_wrap);
    RUN_TEST(test_answer_timeout_survives_clock_wrap);
    RUN_TEST(test_first_refusal_logs_warning_once);
    RUN_TEST(test_refusal_code_in_log);
    RUN_TEST(test_failed_write_logs_warning);
    RUN_TEST(test_each_failure_kind_logged_once);
    RUN_TEST(test_grant_after_refusals_logs_attempts);
    RUN_TEST(test_not_started_write_counts_as_attempt);
    RUN_TEST(test_reset_stops_retries);
    RUN_TEST(test_reset_restarts_backoff);
    RUN_TEST(test_status_retry_counts_down);
    RUN_TEST(test_granted_status_has_no_retry);
    RUN_TEST(test_nonzero_speed_range_requests_control);
    RUN_TEST(test_zero_speed_range_waits_without_request);
    RUN_TEST(test_zero_speed_range_closes_link_after_3s);
    RUN_TEST(test_reset_during_hold_cancels_close);
    RUN_TEST(test_failed_close_requests_control);
    RUN_TEST(test_zero_speed_range_logs_once_per_series);
    RUN_TEST(test_nonzero_range_after_zero_starts_new_series);
    RUN_TEST(test_zero_speed_range_gives_up_after_120s);
    RUN_TEST(test_zero_speed_range_after_giving_up_requests_control);
    RUN_TEST(test_zero_long_after_previous_zero_starts_new_series);
    return UNITY_END();
}
