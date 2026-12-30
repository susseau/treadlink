// Stop of the workout by the user; setUp resets the harness, nothing else to clean up.
// Run: pio test -e native -f test_workout_stop
#include <unity.h>
#include "workout.h"
#include "workout_harness.h"

void setUp(void)
{
    harness_reset();
}

void tearDown(void) {}

// The last packet still reports 1.6 km/h, so the faster command stays unconfirmed
static void run_at_minimum_until_faster_command(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.6f);
    for (int second = 0; second < 30 && harness.speed_command_count == 0; second++) {
        harness_feed_moving(1.6f, 90);
    }
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    TEST_ASSERT_GREATER_THAN_FLOAT(1.6f, harness.speed_commands[0].speed_kmh);
}

static void stop_and_assert_idle(void)
{
    workout_stop(&harness.workout);
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
}

// Counts from before the stop, because hr_lost and hr_high have already sent the same command
static void stop_and_assert_slowed_to_minimum(void)
{
    int commands_before = harness.speed_command_count;

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 1.6f, true);
}

// KA-20
static void test_stop_slows_running_belt_to_minimum(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 3.0f);

    stop_and_assert_slowed_to_minimum();

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
}

static void test_stop_keeps_protection_of_hr_states(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 5.0f);
    for (int second = 0; second < 15; second++) {
        harness_feed_moving(5.0f, 0);
    }
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);

    stop_and_assert_slowed_to_minimum();

    harness_reset();
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 5.0f);
    harness_feed_moving(5.0f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);

    stop_and_assert_slowed_to_minimum();
}

static void test_stop_does_not_raise_slow_belt(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.2f);

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
}

// The belt still reports the minimum, but it is about to speed up
static void test_stop_replaces_unconfirmed_faster_target(void)
{
    run_at_minimum_until_faster_command();

    stop_and_assert_slowed_to_minimum();
}

static void test_stop_before_belt_starts_sends_nothing(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);
    harness_feed_standing(3.0f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
}

// A speed command could start a standing belt again
static void test_stop_with_standing_belt_sends_nothing(void)
{
    run_at_minimum_until_faster_command();
    harness_feed_standing(0.0f, 0);
    int commands_before = harness.speed_command_count;

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);

    harness_reset();
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 5.0f);
    harness.belt_stopped = true;
    harness_feed_standing(5.0f, 0);

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
}

static void test_stop_after_workout_end_sends_nothing(void)
{
    harness_run_until_stopped_by_high_hr();
    int commands_before = harness.speed_command_count;

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);

    harness_reset();
    harness_run_until_finished();
    commands_before = harness.speed_command_count;

    stop_and_assert_idle();

    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_stop_slows_running_belt_to_minimum);
    RUN_TEST(test_stop_keeps_protection_of_hr_states);
    RUN_TEST(test_stop_does_not_raise_slow_belt);
    RUN_TEST(test_stop_replaces_unconfirmed_faster_target);
    RUN_TEST(test_stop_before_belt_starts_sends_nothing);
    RUN_TEST(test_stop_with_standing_belt_sends_nothing);
    RUN_TEST(test_stop_after_workout_end_sends_nothing);
    return UNITY_END();
}
