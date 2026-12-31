// Queue of treadmill Control Point commands; setUp resets the queue and the fakes, nothing else to clean up.
// Run: pio test -e native -f test_cmd_queue
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "cmd_queue.h"

#define FLOAT_TOLERANCE 0.001f
#define MAX_RECORDED 8
#define LOG_TEXT_SIZE 96

static cmdq_t queue;
static cmdq_command_t writes[MAX_RECORDED];
static int write_count;
static int failing_writes_left;
static char log_levels[MAX_RECORDED];
static char log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
static int log_count;

static bool fake_write(const cmdq_command_t *cmd, void *ctx)
{
    (void)ctx;
    if (write_count < MAX_RECORDED) {
        writes[write_count] = *cmd;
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

static const cmdq_io_t fake_io = { .write = fake_write, .log = fake_log, .ctx = NULL };

void setUp(void)
{
    memset(writes, 0, sizeof(writes));
    write_count = 0;
    failing_writes_left = 0;
    log_count = 0;
    cmdq_init(&queue, &fake_io);
}

void tearDown(void) {}

static cmdq_command_t speed_command(float speed_kmh, cmdq_priority_t priority)
{
    return (cmdq_command_t){ .kind = CMDQ_SET_SPEED, .priority = priority, .speed_kmh = speed_kmh };
}

static cmdq_command_t stop_command(void)
{
    return (cmdq_command_t){ .kind = CMDQ_STOP, .priority = CMDQ_SAFETY };
}

static cmdq_command_t start_command(void)
{
    return (cmdq_command_t){ .kind = CMDQ_START, .priority = CMDQ_NORMAL };
}

static cmdq_command_t incline_command(int16_t incline_01pct)
{
    return (cmdq_command_t){ .kind = CMDQ_SET_INCLINE, .priority = CMDQ_NORMAL,
                             .incline_01pct = incline_01pct };
}

static void assert_speed_write(int index, float speed_kmh)
{
    TEST_ASSERT_EQUAL_INT(CMDQ_SET_SPEED, writes[index].kind);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_kmh, writes[index].speed_kmh);
}

static void assert_incline_write(int index, int16_t incline_01pct)
{
    TEST_ASSERT_EQUAL_INT(CMDQ_SET_INCLINE, writes[index].kind);
    TEST_ASSERT_EQUAL_INT16(incline_01pct, writes[index].incline_01pct);
}

static void report_moving_belt(float speed_kmh)
{
    const cmdq_telemetry_t telemetry = { .speed_kmh = speed_kmh, .belt_stopped = false,
                                         .has_incline = false };
    cmdq_on_telemetry(&queue, &telemetry);
}

static void report_stopped_belt(float speed_kmh)
{
    const cmdq_telemetry_t telemetry = { .speed_kmh = speed_kmh, .belt_stopped = true,
                                         .has_incline = false };
    cmdq_on_telemetry(&queue, &telemetry);
}

// KA-5: telemetry alone confirms a speed command, whatever the CP response code was
static void test_speed_confirmed_by_telemetry_without_warning(void)
{
    cmdq_push(&queue, speed_command(8.0f, CMDQ_NORMAL), 0);
    cmdq_on_write_done(&queue, 50);
    report_moving_belt(8.05f);
    cmdq_tick(&queue, 7000);
    cmdq_tick(&queue, 13000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

// KA-6: a safety command is sent before waiting normal ones and drops them
static void test_safety_goes_before_waiting_normal(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(6.0f, CMDQ_NORMAL), 100);
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 200);
    cmdq_on_write_done(&queue, 300);
    cmdq_on_write_done(&queue, 350);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 5.0f);
    assert_speed_write(1, 1.6f);
}

// KA-6: an unconfirmed safety command is repeated every 6 s until telemetry confirms it
static void test_safety_retried_every_6s_until_confirmed(void)
{
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_tick(&queue, 6000);
    cmdq_on_write_done(&queue, 6050);
    cmdq_tick(&queue, 12000);
    cmdq_on_write_done(&queue, 12050);
    report_moving_belt(1.6f);
    cmdq_tick(&queue, 19000);
    cmdq_tick(&queue, 25000);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_speed_write(0, 1.6f);
    assert_speed_write(1, 1.6f);
    assert_speed_write(2, 1.6f);
}

// KA-25: an unconfirmed normal speed command is repeated once, then a warning is logged
static void test_normal_retried_once_then_warns(void)
{
    cmdq_push(&queue, speed_command(9.0f, CMDQ_NORMAL), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_tick(&queue, 6000);
    cmdq_on_write_done(&queue, 6050);
    cmdq_tick(&queue, 12000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 9.0f);
    assert_speed_write(1, 9.0f);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Bieżnia nie przyjęła prędkości 9.0 km/h", log_texts[0]);
}

// The belt ignores the speed while the regulator sends it again every 10 s, before the retry times out
static void test_speed_repeated_every_10s_still_warns(void)
{
    for (uint32_t now_ms = 0; now_ms < 30000; now_ms += 500) {
        report_moving_belt(1.6f);
        if (now_ms % 10000 == 0) {
            cmdq_push(&queue, speed_command(2.5f, CMDQ_NORMAL), now_ms);
        }
        cmdq_tick(&queue, now_ms);
        cmdq_on_write_done(&queue, now_ms + 50);
    }

    TEST_ASSERT_GREATER_OR_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Bieżnia nie przyjęła prędkości 2.5 km/h", log_texts[0]);
}

// A repeat before the first timeout must not use up the retry
static void test_speed_repeated_at_once_is_still_retried(void)
{
    cmdq_push(&queue, speed_command(9.0f, CMDQ_NORMAL), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_push(&queue, speed_command(9.0f, CMDQ_NORMAL), 1000);
    cmdq_on_write_done(&queue, 1050);
    cmdq_tick(&queue, 7000);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

// A different speed is a new command with its own retry
static void test_new_speed_after_retry_gets_own_retry(void)
{
    cmdq_push(&queue, speed_command(9.0f, CMDQ_NORMAL), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_tick(&queue, 6000);
    cmdq_on_write_done(&queue, 6050);
    cmdq_push(&queue, speed_command(9.5f, CMDQ_NORMAL), 10000);
    cmdq_on_write_done(&queue, 10050);
    cmdq_tick(&queue, 16000);

    TEST_ASSERT_EQUAL_INT(4, write_count);
    assert_speed_write(3, 9.5f);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_newer_speed_replaces_waiting_normal(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(6.0f, CMDQ_NORMAL), 100);
    cmdq_push(&queue, speed_command(7.0f, CMDQ_NORMAL), 200);
    cmdq_on_write_done(&queue, 300);
    cmdq_on_write_done(&queue, 350);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 5.0f);
    assert_speed_write(1, 7.0f);
}

static void test_new_safety_replaces_waiting_safety(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 100);
    cmdq_push(&queue, stop_command(), 200);
    cmdq_on_write_done(&queue, 300);
    cmdq_on_write_done(&queue, 350);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 5.0f);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[1].kind);
}

// A normal speed must not displace a safety command still waiting for telemetry
static void test_normal_rejected_while_safety_unconfirmed(void)
{
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_push(&queue, speed_command(2.0f, CMDQ_NORMAL), 100);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_NOT_NULL(strstr(log_texts[0], "2.0"));

    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(1, 1.6f);
}

static void test_normal_rejected_while_safety_write_in_progress(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 100);
    cmdq_push(&queue, speed_command(3.0f, CMDQ_NORMAL), 200);
    cmdq_on_write_done(&queue, 300);
    cmdq_on_write_done(&queue, 350);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 5.0f);
    assert_speed_write(1, 1.6f);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
}

static void test_normal_accepted_after_safety_confirmed(void)
{
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 0);
    cmdq_on_write_done(&queue, 50);
    report_moving_belt(1.6f);
    cmdq_push(&queue, speed_command(2.0f, CMDQ_NORMAL), 1100);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(1, 2.0f);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_incline_accepted_while_safety_unconfirmed(void)
{
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_push(&queue, incline_command(20), 100);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    TEST_ASSERT_EQUAL_INT(CMDQ_SET_INCLINE, writes[1].kind);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_normal_accepted_after_reset(void)
{
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_reset(&queue);
    cmdq_push(&queue, speed_command(2.0f, CMDQ_NORMAL), 100);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_normal_rejected_while_stop_unconfirmed(void)
{
    cmdq_push(&queue, stop_command(), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_push(&queue, speed_command(2.0f, CMDQ_NORMAL), 100);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
}

// After Stop the treadmill keeps reporting the last speed, so the standing belt confirms it
static void test_stop_confirmed_when_belt_stopped_at_last_speed(void)
{
    cmdq_push(&queue, stop_command(), 0);
    cmdq_on_write_done(&queue, 50);
    report_stopped_belt(1.6f);
    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[0].kind);
}

static void test_stop_not_confirmed_while_belt_moves(void)
{
    cmdq_push(&queue, stop_command(), 0);
    cmdq_on_write_done(&queue, 50);
    report_moving_belt(1.6f);
    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[1].kind);
}

static void test_stop_confirmed_at_zero_speed(void)
{
    cmdq_push(&queue, stop_command(), 0);
    cmdq_on_write_done(&queue, 50);
    report_moving_belt(0.0f);
    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
}

static void test_normal_accepted_after_stop_confirmed_by_stopped_belt(void)
{
    cmdq_push(&queue, stop_command(), 0);
    cmdq_on_write_done(&queue, 50);
    report_stopped_belt(1.6f);
    cmdq_push(&queue, speed_command(2.0f, CMDQ_NORMAL), 1100);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(1, 2.0f);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_failed_write_start_is_retried_on_tick(void)
{
    failing_writes_left = 1;

    cmdq_push(&queue, speed_command(4.0f, CMDQ_NORMAL), 0);
    cmdq_tick(&queue, 500);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(1, 4.0f);
}

static void test_incline_waits_behind_speed(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, incline_command(20), 100);
    cmdq_push(&queue, speed_command(6.0f, CMDQ_NORMAL), 200);
    cmdq_on_write_done(&queue, 300);
    cmdq_on_write_done(&queue, 400);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_speed_write(0, 5.0f);
    assert_speed_write(1, 6.0f);
    TEST_ASSERT_EQUAL_INT(CMDQ_SET_INCLINE, writes[2].kind);
    TEST_ASSERT_EQUAL_INT16(20, writes[2].incline_01pct);
}

// KA-6: an incline write in between does not cancel the safety retry
static void test_incline_write_keeps_safety_retry(void)
{
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 0);
    cmdq_on_write_done(&queue, 50);
    cmdq_push(&queue, incline_command(20), 100);
    cmdq_on_write_done(&queue, 150);
    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_speed_write(0, 1.6f);
    TEST_ASSERT_EQUAL_INT(CMDQ_SET_INCLINE, writes[1].kind);
    TEST_ASSERT_EQUAL_INT16(20, writes[1].incline_01pct);
    assert_speed_write(2, 1.6f);
}

// A late write_done must not let the retry of a normal command follow the safety command
static void test_normal_retry_is_dropped_while_safety_waits(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(1.6f, CMDQ_SAFETY), 100);
    cmdq_tick(&queue, 6000);
    cmdq_on_write_done(&queue, 6100);
    cmdq_on_write_done(&queue, 6200);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 5.0f);
    assert_speed_write(1, 1.6f);
}

static void test_reset_drops_pending_and_tracking(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(6.0f, CMDQ_NORMAL), 100);
    cmdq_reset(&queue);
    cmdq_tick(&queue, 7000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
}

// The write in progress still reports write_done, so a new command waits for it
static void test_cancel_pending_keeps_write_in_progress(void)
{
    cmdq_push(&queue, speed_command(5.0f, CMDQ_NORMAL), 0);
    cmdq_push(&queue, speed_command(6.0f, CMDQ_NORMAL), 100);
    cmdq_cancel_pending(&queue);
    cmdq_push(&queue, speed_command(7.0f, CMDQ_NORMAL), 200);
    TEST_ASSERT_EQUAL_INT(1, write_count);

    cmdq_on_write_done(&queue, 300);
    cmdq_tick(&queue, 7000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_speed_write(0, 5.0f);
    assert_speed_write(1, 7.0f);
}

// The two helpers below are only for steps expected to start a write
static void push_and_finish_write(cmdq_command_t cmd, uint32_t now_ms)
{
    cmdq_push(&queue, cmd, now_ms);
    cmdq_on_write_done(&queue, now_ms + 50);
}

static void tick_and_finish_write(uint32_t now_ms)
{
    cmdq_tick(&queue, now_ms);
    cmdq_on_write_done(&queue, now_ms + 50);
}

static void assert_speed_writes(const float *expected_kmh, int expected_count)
{
    TEST_ASSERT_EQUAL_INT(expected_count, write_count);
    for (int i = 0; i < expected_count; i++) {
        assert_speed_write(i, expected_kmh[i]);
    }
}

// The console raised the speed after the confirmed 1.6, so the treadmill would skip a second 1.6
static void repeat_safety_after_console_change(void)
{
    report_moving_belt(2.5f);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 0);
    report_moving_belt(1.6f);
    report_moving_belt(2.5f);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 10000);
}

// The treadmill skips a target equal to the last one, so the retry writes the current speed first
static void test_skipped_speed_is_retried_through_current(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    tick_and_finish_write(6000);
    cmdq_tick(&queue, 6500);
    assert_speed_writes((const float[]){ 2.0f, 1.6f }, 2);

    tick_and_finish_write(7000);
    assert_speed_writes((const float[]){ 2.0f, 1.6f, 2.0f }, 3);

    report_moving_belt(2.0f);
    cmdq_tick(&queue, 14000);
    TEST_ASSERT_EQUAL_INT(3, write_count);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_repeated_safety_goes_through_current(void)
{
    repeat_safety_after_console_change();
    tick_and_finish_write(10600);

    assert_speed_writes((const float[]){ 1.6f, 2.5f, 1.6f }, 3);
}

static void test_new_speed_goes_directly(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    report_moving_belt(2.0f);
    push_and_finish_write(speed_command(3.0f, CMDQ_NORMAL), 1000);

    assert_speed_writes((const float[]){ 2.0f, 3.0f }, 2);
}

static void test_repeated_speed_goes_directly_when_belt_stands(void)
{
    report_stopped_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    tick_and_finish_write(6000);

    assert_speed_writes((const float[]){ 2.0f, 2.0f }, 2);
}

static void test_speed_sent_to_standing_belt_goes_through_current(void)
{
    report_moving_belt(0.0f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 1000);
    tick_and_finish_write(1600);

    assert_speed_writes((const float[]){ 2.0f, 1.6f, 2.0f }, 3);
}

// A belt already heading for the target took the command; writing the current speed would halt it
static void test_retry_waits_while_speed_approaches(void)
{
    report_moving_belt(8.0f);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 0);
    report_moving_belt(5.0f);
    cmdq_tick(&queue, 6000);
    TEST_ASSERT_EQUAL_INT(1, write_count);

    tick_and_finish_write(12000);
    tick_and_finish_write(12600);

    assert_speed_writes((const float[]){ 1.6f, 5.0f, 1.6f }, 3);
}

static void test_repeated_speed_goes_directly_while_approaching(void)
{
    report_moving_belt(8.0f);
    push_and_finish_write(speed_command(1.6f, CMDQ_NORMAL), 0);
    report_moving_belt(5.0f);
    push_and_finish_write(speed_command(1.6f, CMDQ_NORMAL), 1000);

    assert_speed_writes((const float[]){ 1.6f, 1.6f }, 2);
}

static void test_repeated_speed_one_step_away_goes_through_current(void)
{
    report_moving_belt(1.9f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    report_moving_belt(2.0f);
    report_moving_belt(1.9f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 1000);
    tick_and_finish_write(1600);

    assert_speed_writes((const float[]){ 2.0f, 1.9f, 2.0f }, 3);
}

static void test_repeated_speed_goes_directly_within_rounding(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    report_moving_belt(2.01f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 1000);

    assert_speed_writes((const float[]){ 2.0f, 2.0f }, 2);
}

static void test_stop_is_retried_while_speed_approaches(void)
{
    report_moving_belt(8.0f);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 0);
    push_and_finish_write(stop_command(), 1000);
    report_moving_belt(5.0f);
    tick_and_finish_write(7000);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_speed_write(0, 1.6f);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[1].kind);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[2].kind);
}

static void test_stop_does_not_wait_for_held_speed(void)
{
    repeat_safety_after_console_change();
    push_and_finish_write(stop_command(), 10100);
    cmdq_tick(&queue, 10600);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_speed_write(0, 1.6f);
    assert_speed_write(1, 2.5f);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[2].kind);
}

static void test_normal_does_not_replace_held_safety(void)
{
    repeat_safety_after_console_change();
    cmdq_push(&queue, speed_command(3.0f, CMDQ_NORMAL), 10100);
    tick_and_finish_write(10600);

    assert_speed_writes((const float[]){ 1.6f, 2.5f, 1.6f }, 3);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
}

// The treadmill keeps its last target across a lost connection
static void test_target_is_remembered_after_reset(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    cmdq_reset(&queue);
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 1000);
    tick_and_finish_write(1600);

    assert_speed_writes((const float[]){ 2.0f, 1.6f, 2.0f }, 3);
}

static void test_target_is_remembered_after_cancel_pending(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    cmdq_cancel_pending(&queue);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 3000);
    tick_and_finish_write(3600);

    assert_speed_writes((const float[]){ 2.0f, 1.6f, 2.0f }, 3);
}

// The speed from before the lost connection may be stale, so it must not be written as current
static void test_repeated_speed_goes_directly_without_telemetry(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    cmdq_reset(&queue);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 1000);

    assert_speed_writes((const float[]){ 2.0f, 2.0f }, 2);
}

static void test_failed_current_write_is_repeated(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    failing_writes_left = 1;
    // A write that did not start never reports write_done
    cmdq_push(&queue, speed_command(2.0f, CMDQ_NORMAL), 3000);
    tick_and_finish_write(3500);
    tick_and_finish_write(4100);

    assert_speed_writes((const float[]){ 2.0f, 1.6f, 1.6f, 2.0f }, 4);
}

// Telemetry shows a taken command after up to 2.4 s; the current value sent before that would undo it
static void test_safety_repeated_before_telemetry_reacts_goes_directly(void)
{
    report_moving_belt(8.0f);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 0);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 300);

    assert_speed_writes((const float[]){ 1.6f, 1.6f }, 2);
}

// Counted from the first write, so quick repeats cannot postpone the current value forever
static void test_repeats_do_not_extend_wait_for_telemetry(void)
{
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 0);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 2400);
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 2500);
    tick_and_finish_write(3100);

    assert_speed_writes((const float[]){ 2.0f, 2.0f, 1.6f, 2.0f }, 4);
}

// 2^31 ms after the hold ended a signed time difference turns negative again
#define LONG_AFTER_HOLD_MS 2147495000u

static void test_speed_goes_directly_long_after_hold(void)
{
    repeat_safety_after_console_change();
    tick_and_finish_write(10600);
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(3.0f, CMDQ_NORMAL), LONG_AFTER_HOLD_MS);

    assert_speed_writes((const float[]){ 1.6f, 2.5f, 1.6f, 3.0f }, 4);
}

// The target sent without a tick after the hold must end the hold too
static void test_speed_goes_directly_long_after_hold_without_tick(void)
{
    repeat_safety_after_console_change();
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 10700);
    report_moving_belt(1.6f);
    push_and_finish_write(speed_command(3.0f, CMDQ_NORMAL), LONG_AFTER_HOLD_MS);

    assert_speed_writes((const float[]){ 1.6f, 2.5f, 1.6f, 3.0f }, 4);
}

static void test_speed_goes_directly_long_after_stop_during_hold(void)
{
    repeat_safety_after_console_change();
    push_and_finish_write(stop_command(), 10100);
    report_stopped_belt(2.5f);
    cmdq_tick(&queue, 10600);
    push_and_finish_write(speed_command(3.0f, CMDQ_NORMAL), LONG_AFTER_HOLD_MS);

    TEST_ASSERT_EQUAL_INT(4, write_count);
    TEST_ASSERT_EQUAL_INT(CMDQ_STOP, writes[2].kind);
    assert_speed_write(3, 3.0f);
}

static void report_incline(int16_t incline_01pct)
{
    const cmdq_telemetry_t telemetry = { .speed_kmh = 3.0f, .belt_stopped = false,
                                         .has_incline = true, .incline_01pct = incline_01pct };
    cmdq_on_telemetry(&queue, &telemetry);
}

static void assert_incline_writes(const int16_t *expected_01pct, int expected_count)
{
    TEST_ASSERT_EQUAL_INT(expected_count, write_count);
    for (int i = 0; i < expected_count; i++) {
        assert_incline_write(i, expected_01pct[i]);
    }
}

// The console lowered the incline after the confirmed 1.0%, so the treadmill would skip a second 1.0%
static void repeat_incline_after_console_change(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    report_incline(10);
    report_incline(0);
    push_and_finish_write(incline_command(10), 1000);
}

static void test_skipped_incline_is_retried_through_current(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    tick_and_finish_write(6000);
    tick_and_finish_write(6600);
    report_incline(10);
    cmdq_tick(&queue, 13000);

    assert_incline_writes((const int16_t[]){ 10, 0, 10 }, 3);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_incline_warns_after_one_retry(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    tick_and_finish_write(6000);
    tick_and_finish_write(6600);
    cmdq_tick(&queue, 12600);
    cmdq_tick(&queue, 19000);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    TEST_ASSERT_EQUAL_CHAR('W', log_levels[0]);
    TEST_ASSERT_EQUAL_STRING("Bieżnia nie przyjęła nachylenia 1.0%", log_texts[0]);
}

static void test_repeated_incline_goes_through_current(void)
{
    repeat_incline_after_console_change();
    tick_and_finish_write(1600);

    assert_incline_writes((const int16_t[]){ 10, 0, 10 }, 3);
}

static void test_incline_repeated_before_telemetry_reacts_goes_directly(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    push_and_finish_write(incline_command(10), 300);

    assert_incline_writes((const int16_t[]){ 10, 10 }, 2);
}

static void test_new_incline_goes_directly(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    report_incline(10);
    push_and_finish_write(incline_command(20), 1000);

    assert_incline_writes((const int16_t[]){ 10, 20 }, 2);
}

static void test_incline_not_retried_when_belt_stands(void)
{
    const cmdq_telemetry_t standing_belt = { .speed_kmh = 3.0f, .belt_stopped = true,
                                             .has_incline = true, .incline_01pct = 0 };
    cmdq_on_telemetry(&queue, &standing_belt);
    push_and_finish_write(incline_command(10), 0);
    cmdq_tick(&queue, 6000);
    cmdq_tick(&queue, 12000);
    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(0, log_count);

    report_incline(0);
    push_and_finish_write(incline_command(10), 13000);
    tick_and_finish_write(13600);

    assert_incline_writes((const int16_t[]){ 10, 0, 10 }, 3);
}

static void test_incline_retry_waits_while_approaching(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(100), 0);
    report_incline(50);
    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_incline_not_retried_without_incline_telemetry(void)
{
    report_moving_belt(3.0f);
    push_and_finish_write(incline_command(10), 0);
    cmdq_tick(&queue, 6000);
    push_and_finish_write(incline_command(10), 7000);

    assert_incline_writes((const int16_t[]){ 10, 10 }, 2);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

static void test_packet_without_incline_keeps_last_incline(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    report_moving_belt(3.0f);
    tick_and_finish_write(6000);

    assert_incline_writes((const int16_t[]){ 10, 0 }, 2);
}

static void test_normal_speed_does_not_wait_for_held_incline(void)
{
    repeat_incline_after_console_change();
    push_and_finish_write(speed_command(2.0f, CMDQ_NORMAL), 1100);
    TEST_ASSERT_EQUAL_INT(3, write_count);

    tick_and_finish_write(1600);

    TEST_ASSERT_EQUAL_INT(4, write_count);
    assert_incline_write(0, 10);
    assert_incline_write(1, 0);
    assert_speed_write(2, 2.0f);
    assert_incline_write(3, 10);
}

static void test_safety_speed_cancels_held_incline(void)
{
    repeat_incline_after_console_change();
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 1100);
    cmdq_tick(&queue, 1600);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_incline_write(0, 10);
    assert_incline_write(1, 0);
    assert_speed_write(2, 1.6f);
}

static void test_safety_cancels_incline_retry(void)
{
    const cmdq_telemetry_t safety_speed_reached = { .speed_kmh = 1.6f, .belt_stopped = false,
                                                    .has_incline = true, .incline_01pct = 0 };
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 100);
    cmdq_on_telemetry(&queue, &safety_speed_reached);
    cmdq_tick(&queue, 6000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_incline_write(0, 10);
    assert_speed_write(1, 1.6f);
}

static void test_incline_target_is_remembered_after_reset(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    cmdq_reset(&queue);
    report_incline(0);
    push_and_finish_write(incline_command(10), 1000);
    tick_and_finish_write(1600);

    assert_incline_writes((const int16_t[]){ 10, 0, 10 }, 3);
}

static void test_incline_target_is_remembered_after_cancel_pending(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    cmdq_cancel_pending(&queue);
    push_and_finish_write(incline_command(10), 3000);
    tick_and_finish_write(3600);

    assert_incline_writes((const int16_t[]){ 10, 0, 10 }, 3);
}

// The incline from before the lost connection may be stale, so it must not be written as current
static void test_repeated_incline_goes_directly_without_incline_since_reset(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    cmdq_reset(&queue);
    report_moving_belt(3.0f);
    push_and_finish_write(incline_command(10), 1000);

    assert_incline_writes((const int16_t[]){ 10, 10 }, 2);
}

static void test_incline_retry_does_not_replace_waiting_start(void)
{
    report_incline(0);
    push_and_finish_write(incline_command(10), 0);
    failing_writes_left = 1;
    // A write that did not start never reports write_done
    cmdq_push(&queue, start_command(), 100);
    tick_and_finish_write(6000);
    cmdq_tick(&queue, 7000);

    TEST_ASSERT_EQUAL_INT(3, write_count);
    assert_incline_write(0, 10);
    TEST_ASSERT_EQUAL_INT(CMDQ_START, writes[1].kind);
    TEST_ASSERT_EQUAL_INT(CMDQ_START, writes[2].kind);
}

// Unlike a normal speed, an incline does not override the safety command it follows
static void test_incline_is_retried_while_safety_waits(void)
{
    report_incline(0);
    push_and_finish_write(speed_command(1.6f, CMDQ_SAFETY), 0);
    push_and_finish_write(incline_command(10), 100);
    cmdq_tick(&queue, 6100);
    cmdq_on_write_done(&queue, 6150);
    cmdq_on_write_done(&queue, 6200);
    tick_and_finish_write(6700);
    tick_and_finish_write(6800);

    TEST_ASSERT_EQUAL_INT(6, write_count);
    assert_speed_write(0, 1.6f);
    assert_incline_write(1, 10);
    assert_speed_write(2, 3.0f);
    assert_incline_write(3, 0);
    assert_speed_write(4, 1.6f);
    assert_incline_write(5, 10);
    TEST_ASSERT_EQUAL_INT(0, log_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_speed_confirmed_by_telemetry_without_warning);
    RUN_TEST(test_safety_goes_before_waiting_normal);
    RUN_TEST(test_safety_retried_every_6s_until_confirmed);
    RUN_TEST(test_normal_retried_once_then_warns);
    RUN_TEST(test_speed_repeated_every_10s_still_warns);
    RUN_TEST(test_speed_repeated_at_once_is_still_retried);
    RUN_TEST(test_new_speed_after_retry_gets_own_retry);
    RUN_TEST(test_newer_speed_replaces_waiting_normal);
    RUN_TEST(test_new_safety_replaces_waiting_safety);
    RUN_TEST(test_normal_rejected_while_safety_unconfirmed);
    RUN_TEST(test_normal_rejected_while_safety_write_in_progress);
    RUN_TEST(test_normal_accepted_after_safety_confirmed);
    RUN_TEST(test_incline_accepted_while_safety_unconfirmed);
    RUN_TEST(test_normal_accepted_after_reset);
    RUN_TEST(test_normal_rejected_while_stop_unconfirmed);
    RUN_TEST(test_stop_confirmed_when_belt_stopped_at_last_speed);
    RUN_TEST(test_stop_not_confirmed_while_belt_moves);
    RUN_TEST(test_stop_confirmed_at_zero_speed);
    RUN_TEST(test_normal_accepted_after_stop_confirmed_by_stopped_belt);
    RUN_TEST(test_failed_write_start_is_retried_on_tick);
    RUN_TEST(test_incline_waits_behind_speed);
    RUN_TEST(test_incline_write_keeps_safety_retry);
    RUN_TEST(test_normal_retry_is_dropped_while_safety_waits);
    RUN_TEST(test_reset_drops_pending_and_tracking);
    RUN_TEST(test_cancel_pending_keeps_write_in_progress);
    RUN_TEST(test_skipped_speed_is_retried_through_current);
    RUN_TEST(test_repeated_safety_goes_through_current);
    RUN_TEST(test_new_speed_goes_directly);
    RUN_TEST(test_repeated_speed_goes_directly_when_belt_stands);
    RUN_TEST(test_speed_sent_to_standing_belt_goes_through_current);
    RUN_TEST(test_retry_waits_while_speed_approaches);
    RUN_TEST(test_repeated_speed_goes_directly_while_approaching);
    RUN_TEST(test_repeated_speed_one_step_away_goes_through_current);
    RUN_TEST(test_repeated_speed_goes_directly_within_rounding);
    RUN_TEST(test_stop_is_retried_while_speed_approaches);
    RUN_TEST(test_stop_does_not_wait_for_held_speed);
    RUN_TEST(test_normal_does_not_replace_held_safety);
    RUN_TEST(test_target_is_remembered_after_reset);
    RUN_TEST(test_target_is_remembered_after_cancel_pending);
    RUN_TEST(test_repeated_speed_goes_directly_without_telemetry);
    RUN_TEST(test_failed_current_write_is_repeated);
    RUN_TEST(test_safety_repeated_before_telemetry_reacts_goes_directly);
    RUN_TEST(test_incline_repeated_before_telemetry_reacts_goes_directly);
    RUN_TEST(test_repeats_do_not_extend_wait_for_telemetry);
    RUN_TEST(test_speed_goes_directly_long_after_hold);
    RUN_TEST(test_speed_goes_directly_long_after_hold_without_tick);
    RUN_TEST(test_speed_goes_directly_long_after_stop_during_hold);
    RUN_TEST(test_skipped_incline_is_retried_through_current);
    RUN_TEST(test_incline_warns_after_one_retry);
    RUN_TEST(test_repeated_incline_goes_through_current);
    RUN_TEST(test_new_incline_goes_directly);
    RUN_TEST(test_incline_not_retried_when_belt_stands);
    RUN_TEST(test_incline_retry_waits_while_approaching);
    RUN_TEST(test_incline_not_retried_without_incline_telemetry);
    RUN_TEST(test_packet_without_incline_keeps_last_incline);
    RUN_TEST(test_normal_speed_does_not_wait_for_held_incline);
    RUN_TEST(test_safety_speed_cancels_held_incline);
    RUN_TEST(test_safety_cancels_incline_retry);
    RUN_TEST(test_incline_target_is_remembered_after_reset);
    RUN_TEST(test_incline_target_is_remembered_after_cancel_pending);
    RUN_TEST(test_repeated_incline_goes_directly_without_incline_since_reset);
    RUN_TEST(test_incline_retry_does_not_replace_waiting_start);
    RUN_TEST(test_incline_is_retried_while_safety_waits);
    return UNITY_END();
}
