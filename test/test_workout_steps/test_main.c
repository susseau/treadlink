// Workout steps: boundaries, remaining time and the trace step; setUp resets the harness, nothing else to clean up.
// Run: pio test -e native -f test_workout_steps
#include <limits.h>
#include <unity.h>
#include "workout.h"
#include "workout_harness.h"

#define SPEED_KMH 6.0f
#define HR_BPM 127
#define HR_ABOVE_MAX_BPM 180
#define MIN_SPEED_KMH 1.6f

static const workout_plan_t TWO_STEP_PLAN = {
    .steps = {
        { .hr_low = 117, .hr_high = 137, .duration_s = 60 },
        { .hr_low = 138, .hr_high = 148, .duration_s = 60, .repeat = 1, .repeat_count = 1 },
    },
    .step_count = 2,
};

void setUp(void)
{
    harness_reset();
}

void tearDown(void) {}

static void feed_seconds(int seconds, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_moving(SPEED_KMH, hr_bpm);
    }
}

static void assert_step(int step, int hr_low, int hr_high)
{
    workout_status_t status = harness_status();
    TEST_ASSERT_EQUAL_INT(step, status.step);
    TEST_ASSERT_EQUAL_INT(2, status.step_count);
    TEST_ASSERT_EQUAL_INT(hr_low, status.hr_low);
    TEST_ASSERT_EQUAL_INT(hr_high, status.hr_high);
}

static void assert_start_result(workout_start_result_t expected, const workout_plan_t *plan,
                                const char *reason)
{
    harness_reset();
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, harness_start_workout(plan), reason);
}

static void test_range_changes_at_step_boundary(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);

    feed_seconds(59, HR_BPM);
    assert_step(1, 117, 137);

    feed_seconds(1, HR_BPM);
    assert_step(2, 138, 148);
}

static void test_regulator_follows_new_range(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);

    feed_seconds(59, HR_BPM);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);

    feed_seconds(16, HR_BPM);
    TEST_ASSERT_GREATER_THAN_INT(0, harness.speed_command_count);
    TEST_ASSERT_GREATER_THAN_FLOAT(6.0f, harness.speed_commands[0].speed_kmh);
}

static void test_workout_ends_after_all_steps(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);

    feed_seconds(119, HR_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(1, harness_status().remaining_s);

    feed_seconds(1, HR_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    assert_step(2, 138, 148);
}

static void test_step_changes_in_hr_lost(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);
    feed_seconds(39, HR_BPM);

    feed_seconds(21, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    assert_step(2, 138, 148);

    feed_seconds(60, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
}

static void test_start_rejects_invalid_steps(void)
{
    workout_plan_t short_step = TWO_STEP_PLAN;
    short_step.steps[0].duration_s = 29;
    assert_start_result(WORKOUT_START_INVALID, &short_step, "step of 29 s");

    workout_plan_t long_sum = TWO_STEP_PLAN;
    long_sum.steps[0].duration_s = 3600;
    long_sum.steps[1].duration_s = 3601;
    assert_start_result(WORKOUT_START_INVALID, &long_sum, "sum of 7201 s");

    workout_plan_t negative_low = TWO_STEP_PLAN;
    negative_low.steps[0].hr_low = -1;
    assert_start_result(WORKOUT_START_INVALID, &negative_low, "hr_low -1");

    workout_plan_t high_above_max = TWO_STEP_PLAN;
    high_above_max.steps[1].hr_high = 176;
    assert_start_result(WORKOUT_START_INVALID, &high_above_max, "hr_high 176 in the second step");

    workout_plan_t no_steps = TWO_STEP_PLAN;
    no_steps.step_count = 0;
    assert_start_result(WORKOUT_START_INVALID, &no_steps, "no steps");

    workout_plan_t overflowing = TWO_STEP_PLAN;
    overflowing.steps[0].duration_s = INT_MAX;
    assert_start_result(WORKOUT_START_INVALID, &overflowing, "step of INT_MAX s");
}

static void test_start_accepts_limits(void)
{
    workout_plan_t shortest = TWO_STEP_PLAN;
    shortest.steps[0].duration_s = 30;
    shortest.steps[1].duration_s = 30;
    assert_start_result(WORKOUT_START_OK, &shortest, "30 s + 30 s");
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);

    workout_plan_t longest = TWO_STEP_PLAN;
    longest.steps[0].duration_s = 3600;
    longest.steps[1].duration_s = 3600;
    assert_start_result(WORKOUT_START_OK, &longest, "sum of 7200 s");
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
}

static void test_armed_describes_first_step(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, harness_start_workout(&TWO_STEP_PLAN));

    workout_status_t status = harness_status();
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status.state);
    assert_step(1, 117, 137);
    TEST_ASSERT_EQUAL_UINT8(0, status.repeat);
    TEST_ASSERT_EQUAL_UINT8(0, status.repeat_count);
    TEST_ASSERT_EQUAL_UINT32(60, status.step_remaining_s);
    TEST_ASSERT_TRUE(status.has_next);
    TEST_ASSERT_EQUAL_INT(138, status.next_step.hr_low);
    TEST_ASSERT_EQUAL_INT(148, status.next_step.hr_high);
    TEST_ASSERT_EQUAL_INT(60, status.next_step.duration_s);
}

static void test_step_remaining_counts_down(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);

    feed_seconds(45, HR_BPM);
    TEST_ASSERT_EQUAL_UINT32(15, harness_status().step_remaining_s);

    feed_seconds(15, HR_BPM);
    workout_status_t status = harness_status();
    TEST_ASSERT_EQUAL_UINT32(60, status.step_remaining_s);
    TEST_ASSERT_FALSE(status.has_next);
    TEST_ASSERT_EQUAL_UINT8(1, status.repeat);
    TEST_ASSERT_EQUAL_UINT8(1, status.repeat_count);
}

static void test_finished_describes_last_step(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);

    feed_seconds(120, HR_BPM);

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    assert_step(2, 138, 148);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().step_remaining_s);
}

static void test_hr_high_after_time_is_up(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);
    feed_seconds(99, HR_BPM);

    feed_seconds(26, HR_ABOVE_MAX_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    assert_step(2, 138, 148);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().remaining_s);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().step_remaining_s);

    feed_seconds(1, 130);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
}

static void test_hr_high_crosses_step_boundary(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);
    feed_seconds(39, HR_BPM);

    feed_seconds(31, HR_ABOVE_MAX_BPM);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    assert_step(2, 138, 148);
}

static void feed_seconds_at_min_speed(int seconds, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_moving(MIN_SPEED_KMH, hr_bpm);
    }
}

static void assert_stopped_in_second_step(uint32_t step_remaining_s)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
    assert_step(2, 138, 148);
    TEST_ASSERT_EQUAL_UINT32(step_remaining_s, harness_status().step_remaining_s);
}

// The protection stops the belt 60 s after the 10th second, so 50 s of the plan are left
static void test_stopped_freezes_step_time(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);
    feed_seconds(9, HR_BPM);

    feed_seconds_at_min_speed(61, HR_ABOVE_MAX_BPM);
    assert_stopped_in_second_step(50);

    feed_seconds_at_min_speed(20, HR_ABOVE_MAX_BPM);
    assert_stopped_in_second_step(50);
}

static void test_trace_step_changes_after_boundary(void)
{
    workout_plan_t plan = TWO_STEP_PLAN;
    plan.steps[0].duration_s = 31;
    harness_start_running(&plan, SPEED_KMH);

    feed_seconds(40, HR_BPM);

    TEST_ASSERT_EQUAL_INT(8, harness.trace_row_count);
    for (int index = 0; index < 8; index++) {
        TEST_ASSERT_EQUAL_UINT16(5 * (index + 1), harness.trace_rows[index].t_s);
    }
    const workout_trace_sample_t *last_before_boundary = &harness.trace_rows[5];
    TEST_ASSERT_EQUAL_UINT16(30, last_before_boundary->t_s);
    TEST_ASSERT_EQUAL_UINT8(1, last_before_boundary->step);
    TEST_ASSERT_EQUAL_UINT8(WORKOUT_TRACE_PHASE_REGULATOR, last_before_boundary->phase);
    const workout_trace_sample_t *first_after_boundary = &harness.trace_rows[6];
    TEST_ASSERT_EQUAL_UINT16(35, first_after_boundary->t_s);
    TEST_ASSERT_EQUAL_UINT8(2, first_after_boundary->step);
}

static void test_trace_phase_is_empty_outside_running(void)
{
    harness_start_running(&TWO_STEP_PLAN, SPEED_KMH);

    feed_seconds(20, 0);

    TEST_ASSERT_EQUAL_INT(4, harness.trace_row_count);
    TEST_ASSERT_EQUAL_STRING("hr_lost", harness.trace_rows[3].state);
    TEST_ASSERT_EQUAL_UINT8(WORKOUT_TRACE_PHASE_NONE, harness.trace_rows[3].phase);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_range_changes_at_step_boundary);
    RUN_TEST(test_regulator_follows_new_range);
    RUN_TEST(test_workout_ends_after_all_steps);
    RUN_TEST(test_step_changes_in_hr_lost);
    RUN_TEST(test_start_rejects_invalid_steps);
    RUN_TEST(test_start_accepts_limits);
    RUN_TEST(test_armed_describes_first_step);
    RUN_TEST(test_step_remaining_counts_down);
    RUN_TEST(test_finished_describes_last_step);
    RUN_TEST(test_hr_high_after_time_is_up);
    RUN_TEST(test_hr_high_crosses_step_boundary);
    RUN_TEST(test_stopped_freezes_step_time);
    RUN_TEST(test_trace_step_changes_after_boundary);
    RUN_TEST(test_trace_phase_is_empty_outside_running);
    return UNITY_END();
}
