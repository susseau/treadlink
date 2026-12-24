// Late execution of a superseded command versus a manual speed change; setUp resets the harness, nothing else to clean up.
// Run: pio test -e native -f test_workout_console
#include <string.h>
#include <unity.h>
#include "workout_harness.h"

void setUp(void)
{
    harness_reset();
}

void tearDown(void) {}

static void feed_seconds(int seconds, float speed_kmh, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_moving(speed_kmh, hr_bpm);
    }
}

// The regulator replaces the safety command 1.6 with 5.9 before the belt slows
// down; ends 1 s after the command 5.9
static void supersede_safety_command(void)
{
    harness_run_with_confirmed_target(6.0f);
    feed_seconds(10, 6.0f, 127);
    feed_seconds(1, 6.0f, 180);
    feed_seconds(1, 6.0f, 127);
    feed_seconds(1, 6.0f, 127);

    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(0, 1.6f, true);
    harness_assert_speed_command(1, 5.9f, false);
}

static int count_manual_changes(void)
{
    const char *prefix = "Ręczna zmiana prędkości";
    int count = 0;
    for (int index = 0; index < harness.log_count && index < HARNESS_MAX_RECORDED; index++) {
        if (strncmp(harness.log_texts[index], prefix, strlen(prefix)) == 0) count++;
    }
    return count;
}

static void test_late_superseded_command_is_not_manual(void)
{
    supersede_safety_command();

    feed_seconds(7, 6.0f, 127);
    feed_seconds(3, 1.6f, 127);

    TEST_ASSERT_EQUAL_INT(0, count_manual_changes());
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 1.6f, harness_status().target_kmh);
}

static void test_belt_slowing_to_superseded_command_is_not_manual(void)
{
    supersede_safety_command();

    feed_seconds(1, 4.5f, 127);
    feed_seconds(1, 3.0f, 127);
    feed_seconds(3, 1.6f, 127);

    TEST_ASSERT_EQUAL_INT(0, count_manual_changes());
}

static void test_newest_command_after_superseded_one_is_not_manual(void)
{
    supersede_safety_command();

    feed_seconds(2, 1.6f, 127);
    feed_seconds(1, 3.5f, 127);
    feed_seconds(2, 5.9f, 127);

    TEST_ASSERT_EQUAL_INT(0, count_manual_changes());
}

static void test_regulator_continues_from_late_speed(void)
{
    supersede_safety_command();

    feed_seconds(3, 1.6f, 127);
    feed_seconds(40, 1.6f, 110);

    TEST_ASSERT_EQUAL_INT(0, count_manual_changes());
    TEST_ASSERT_GREATER_THAN_INT(2, harness.speed_command_count);
    harness_assert_speed_command(2, 2.1f, false);
}

static void test_speed_outside_both_commands_is_manual(void)
{
    supersede_safety_command();

    feed_seconds(1, 7.0f, 127);

    TEST_ASSERT_EQUAL_INT(1, count_manual_changes());
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 7.0 km/h");
}

static void test_change_after_manual_one_is_manual(void)
{
    supersede_safety_command();

    feed_seconds(2, 7.0f, 127);
    feed_seconds(1, 5.0f, 127);

    TEST_ASSERT_EQUAL_INT(2, count_manual_changes());
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 5.0 km/h");
}

static void test_change_after_both_commands_were_reached_is_manual(void)
{
    supersede_safety_command();

    feed_seconds(3, 1.6f, 127);
    feed_seconds(3, 5.9f, 127);
    feed_seconds(1, 3.0f, 127);

    TEST_ASSERT_EQUAL_INT(1, count_manual_changes());
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 3.0 km/h");
}

static void test_belt_just_below_superseded_command_is_not_manual(void)
{
    supersede_safety_command();

    feed_seconds(1, 1.5f, 127);

    TEST_ASSERT_EQUAL_INT(0, count_manual_changes());
}

static void test_speed_past_tolerance_of_superseded_command_is_manual(void)
{
    supersede_safety_command();

    feed_seconds(1, 1.4f, 127);

    TEST_ASSERT_EQUAL_INT(1, count_manual_changes());
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 1.4 km/h");
}

static void test_change_after_both_commands_were_nearly_reached_is_manual(void)
{
    supersede_safety_command();

    feed_seconds(3, 1.5f, 127);
    feed_seconds(3, 5.8f, 127);
    feed_seconds(1, 3.0f, 127);

    TEST_ASSERT_EQUAL_INT(1, count_manual_changes());
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 3.0 km/h");
}

static void test_late_command_within_29_s_is_not_manual(void)
{
    supersede_safety_command();

    feed_seconds(27, 6.0f, 127);
    feed_seconds(1, 1.6f, 127);

    TEST_ASSERT_EQUAL_INT(0, count_manual_changes());
}

static void test_change_after_30_s_is_manual(void)
{
    supersede_safety_command();

    feed_seconds(28, 6.0f, 127);
    feed_seconds(1, 1.6f, 127);

    TEST_ASSERT_EQUAL_INT(1, count_manual_changes());
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 1.6 km/h");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_late_superseded_command_is_not_manual);
    RUN_TEST(test_belt_slowing_to_superseded_command_is_not_manual);
    RUN_TEST(test_newest_command_after_superseded_one_is_not_manual);
    RUN_TEST(test_regulator_continues_from_late_speed);
    RUN_TEST(test_speed_outside_both_commands_is_manual);
    RUN_TEST(test_change_after_manual_one_is_manual);
    RUN_TEST(test_change_after_both_commands_were_reached_is_manual);
    RUN_TEST(test_belt_just_below_superseded_command_is_not_manual);
    RUN_TEST(test_speed_past_tolerance_of_superseded_command_is_manual);
    RUN_TEST(test_change_after_both_commands_were_nearly_reached_is_manual);
    RUN_TEST(test_late_command_within_29_s_is_not_manual);
    RUN_TEST(test_change_after_30_s_is_manual);
    return UNITY_END();
}
