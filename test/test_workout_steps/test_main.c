#include <limits.h>
#include <unity.h>
#include "workout.h"
#include "workout_harness.h"

#define SPEED_KMH 6.0f
#define HR_BPM 127

static const workout_plan_t TWO_STEP_PLAN = {
    .steps = {
        { .hr_low = 117, .hr_high = 137, .duration_s = 60 },
        { .hr_low = 138, .hr_high = 148, .duration_s = 60 },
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_range_changes_at_step_boundary);
    RUN_TEST(test_regulator_follows_new_range);
    RUN_TEST(test_workout_ends_after_all_steps);
    RUN_TEST(test_step_changes_in_hr_lost);
    RUN_TEST(test_start_rejects_invalid_steps);
    RUN_TEST(test_start_accepts_limits);
    return UNITY_END();
}
