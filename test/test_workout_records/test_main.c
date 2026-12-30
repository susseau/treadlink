// Trace rows and lifecycle events of the workout; setUp resets the harness, nothing else to clean up.
// Run: pio test -e native -f test_workout_records
#include <string.h>
#include <unity.h>
#include "hr_regulator.h"
#include "workout.h"
#include "workout_harness.h"

void setUp(void)
{
    harness_reset();
}

void tearDown(void) {}

static int count_rows_in_state(const char *state)
{
    int count = 0;
    for (int index = 0; index < harness.trace_row_count && index < HARNESS_MAX_TRACE_ROWS; index++) {
        if (strcmp(harness.trace_rows[index].state, state) == 0) count++;
    }
    return count;
}

static int count_rows_with_increments_outside_running(void)
{
    int count = 0;
    for (int index = 0; index < harness.trace_row_count && index < HARNESS_MAX_TRACE_ROWS; index++) {
        bool running = strcmp(harness.trace_rows[index].state, "running") == 0;
        if (!running && harness.trace_rows[index].has_increments) count++;
    }
    return count;
}

// 11 packets one second apart: 10 s since the first one with speed 0
static void stand_belt_until_workout_ends(void)
{
    for (int packet = 0; packet < 11; packet++) {
        harness_feed_standing(0.0f, 0);
    }
}

static void assert_lifecycle_started_then_ended(void)
{
    TEST_ASSERT_EQUAL_INT(2, harness.lifecycle_event_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_LIFECYCLE_STARTED, harness.lifecycle_events[0]);
    TEST_ASSERT_EQUAL_INT(WORKOUT_LIFECYCLE_ENDED, harness.lifecycle_events[1]);
}

// KA-10
static void test_trace_row_every_5_s(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 600; second++) {
        harness_feed_moving(6.0f, 125);
    }

    TEST_ASSERT_GREATER_OR_EQUAL_INT(120, harness.trace_row_count);
    for (int index = 0; index < 120; index++) {
        TEST_ASSERT_EQUAL_UINT16(5 * (index + 1), harness.trace_rows[index].t_s);
        TEST_ASSERT_EQUAL_STRING("running", harness.trace_rows[index].state);
        TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 6.0f, harness.trace_rows[index].speed_kmh);
        TEST_ASSERT_EQUAL_UINT8(117, harness.trace_rows[index].hr_low);
        TEST_ASSERT_EQUAL_UINT8(125, harness.trace_rows[index].hr_bpm);
    }
}

static void test_trace_continues_in_hr_lost_and_finished(void)
{
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 6.0f);
    for (int second = 0; second < 20; second++) {
        harness_feed_moving(6.0f, 125);
    }

    // 20 s without heart rate, then the remaining 20 s of the plan and 10 s after it
    for (int second = 0; second < 50; second++) {
        harness_feed_moving(6.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    TEST_ASSERT_GREATER_THAN_INT(0, count_rows_in_state("hr_lost"));
    TEST_ASSERT_GREATER_THAN_INT(0, count_rows_in_state("finished"));
    TEST_ASSERT_EQUAL_INT(0, count_rows_with_increments_outside_running());
}

static void test_no_trace_in_armed_or_idle(void)
{
    for (int second = 0; second < 5; second++) {
        harness_feed_standing(0.0f, 0);
    }
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);

    for (int second = 0; second < 30; second++) {
        harness_feed_standing(0.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.trace_row_count);
}

// KA-13
static void test_lifecycle_started_once_ended_once(void)
{
    harness_run_until_finished();

    stand_belt_until_workout_ends();

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    assert_lifecycle_started_then_ended();
}

static void test_lifecycle_ended_on_stop_from_running(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    workout_stop(&harness.workout);

    assert_lifecycle_started_then_ended();
}

static void test_no_lifecycle_when_stopped_in_armed(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);
    harness_feed_standing(0.0f, 0);

    workout_stop(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.lifecycle_event_count);
}

static void test_null_trace_and_lifecycle_are_skipped(void)
{
    workout_io_t io_without_trace = harness_io;
    io_without_trace.trace = NULL;
    io_without_trace.lifecycle = NULL;
    workout_init(&harness.workout, &io_without_trace, &HR_REG_DEFAULT_PARAMS);

    harness_run_until_finished();

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.trace_row_count);
    TEST_ASSERT_EQUAL_INT(0, harness.lifecycle_event_count);
}

static void test_trace_row_holds_adopted_console_target(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 5; second++) {
        harness_feed_moving(6.0f, 125);
    }

    TEST_ASSERT_EQUAL_INT(1, harness.trace_row_count);
    TEST_ASSERT_TRUE(harness.trace_rows[0].has_target);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 6.0f, harness.trace_rows[0].target_kmh);
}

static void test_trace_row_holds_hr_average(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 5; second++) {
        harness_feed_moving(6.0f, 125);
    }

    TEST_ASSERT_EQUAL_INT(1, harness.trace_row_count);
    TEST_ASSERT_TRUE(harness.trace_rows[0].has_hr_avg);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 125.0f, harness.trace_rows[0].hr_avg_bpm);
}

// At a steady 90 bpm the error is 127 - 90 = 37: dv_i = 0.003 x 37 x 5 s = 0.555 km/h,
// dv_p = 0 because the error does not change between cycles
static void test_running_trace_row_holds_regulator_increments(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 10; second++) {
        harness_feed_moving(6.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(2, harness.trace_row_count);
    TEST_ASSERT_EQUAL_STRING("running", harness.trace_rows[1].state);
    TEST_ASSERT_TRUE(harness.trace_rows[1].has_increments);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 0.0f, harness.trace_rows[1].dv_p_kmh);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 0.555f, harness.trace_rows[1].dv_i_kmh);
}

static void test_lifecycle_ended_on_disconnect_while_running(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    workout_on_disconnect(&harness.workout);

    assert_lifecycle_started_then_ended();
}

static void test_lifecycle_ended_when_hr_high_stops_belt(void)
{
    harness_run_until_stopped_by_high_hr();

    assert_lifecycle_started_then_ended();
}

static void test_lifecycle_ended_when_belt_stands_long_while_running(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    stand_belt_until_workout_ends();

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    assert_lifecycle_started_then_ended();
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_trace_row_every_5_s);
    RUN_TEST(test_trace_continues_in_hr_lost_and_finished);
    RUN_TEST(test_no_trace_in_armed_or_idle);
    RUN_TEST(test_lifecycle_started_once_ended_once);
    RUN_TEST(test_lifecycle_ended_on_stop_from_running);
    RUN_TEST(test_no_lifecycle_when_stopped_in_armed);
    RUN_TEST(test_null_trace_and_lifecycle_are_skipped);
    RUN_TEST(test_trace_row_holds_adopted_console_target);
    RUN_TEST(test_trace_row_holds_hr_average);
    RUN_TEST(test_running_trace_row_holds_regulator_increments);
    RUN_TEST(test_lifecycle_ended_on_disconnect_while_running);
    RUN_TEST(test_lifecycle_ended_when_hr_high_stops_belt);
    RUN_TEST(test_lifecycle_ended_when_belt_stands_long_while_running);
    return UNITY_END();
}
