// Workout state machine, its log and trace samples; setUp resets the harness, nothing else to clean up.
// Run: pio test -e native -f test_workout_core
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

// The treadmill counts from 500 m at the start of the workout to 700 m at its end
static void run_200_m_until_finished(void)
{
    harness.distance_m = 500;
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 5.0f);
    harness.distance_m = 700;
    harness_feed_one_minute_plan_to_its_end();
}

static void test_valid_plan_arms_workout(void)
{
    workout_start_result_t result = harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, result);
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(600, harness_status().remaining_s);
    TEST_ASSERT_FALSE(harness_status().has_target);
}

// KA-18
static void test_start_rejects_low_not_below_high(void)
{
    workout_plan_t plan = harness_one_step_plan(137, 137, 600);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, harness_start_workout(&plan));
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
}

static void test_start_rejects_high_above_hr_max(void)
{
    workout_plan_t plan = harness_one_step_plan(117, 180, 600);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, harness_start_workout(&plan));
}

static void test_start_rejects_duration_outside_60_7200(void)
{
    workout_plan_t too_short = harness_one_step_plan(117, 137, 59);
    workout_plan_t too_long = harness_one_step_plan(117, 137, 7201);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, harness_start_workout(&too_short));
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, harness_start_workout(&too_long));
}

static void test_start_without_control_is_refused(void)
{
    workout_start_result_t result = workout_start(&harness.workout, &HARNESS_TEN_MINUTE_PLAN, &HARNESS_LIMITS, false, harness.now_ms);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_NO_CONTROL, result);
}

static void test_start_while_active_is_refused(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_ACTIVE, harness_start_workout(&HARNESS_TEN_MINUTE_PLAN));
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
}

static void test_armed_waits_while_belt_stands(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);

    for (int second = 0; second < 30; second++) {
        harness_feed_standing(0.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
}

static void test_armed_waits_until_elapsed_exceeds_first_telemetry(void)
{
    harness.elapsed_s = 500;
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);
    harness_feed_standing(3.0f, 0);

    // The treadmill resets its elapsed time: 500 -> 0 -> 1
    harness.elapsed_s = 0;
    harness_feed_standing(3.0f, 0);
    harness_feed_moving(3.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);

    harness.elapsed_s = 500;
    harness_feed_moving(3.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
}

// KA-9
static void test_belt_start_keeps_console_speed(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);
    harness_feed_standing(6.5f, 0);
    harness_feed_moving(6.5f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 6.5f, harness_status().target_kmh);
    TEST_ASSERT_TRUE(harness_status().has_target);
    TEST_ASSERT_EQUAL_UINT32(600, harness_status().remaining_s);

    for (int second = 0; second < 10; second++) {
        harness_feed_moving(6.5f, 0);
    }

    TEST_ASSERT_EQUAL_UINT32(590, harness_status().remaining_s);
}

static void test_status_has_plan_duration(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 10; second++) {
        harness_feed_moving(6.0f, 125);
    }

    TEST_ASSERT_EQUAL_UINT32(600, harness_status().duration_s);
    TEST_ASSERT_EQUAL_UINT32(590, harness_status().remaining_s);
}

static void test_status_has_workout_name(void)
{
    workout_plan_t plan = harness_one_step_plan(117, 137, 600);
    strcpy(plan.name, "Baza");

    harness_start_workout(&plan);
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
    TEST_ASSERT_EQUAL_STRING("Baza", harness_status().name);

    harness_feed_standing(6.0f, 0);
    harness_feed_moving(6.0f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    TEST_ASSERT_EQUAL_STRING("Baza", harness_status().name);

    workout_stop(&harness.workout);
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_STRING("", harness_status().name);
}

static void test_distance_counts_from_workout_start(void)
{
    harness.distance_m = 500;
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    TEST_ASSERT_EQUAL_UINT32(0, harness_status().distance_m);

    harness.distance_m = 512;
    harness_feed_moving(6.0f, 125);

    TEST_ASSERT_EQUAL_UINT32(12, harness_status().distance_m);
}

static void test_distance_is_zero_until_belt_starts(void)
{
    harness.distance_m = 500;
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);

    harness_feed_standing(0.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().distance_m);
}

static void test_distance_freezes_when_workout_ends(void)
{
    run_200_m_until_finished();

    harness.distance_m = 750;
    harness_feed_moving(5.0f, 125);

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(200, harness_status().distance_m);
}

static void test_next_workout_counts_distance_anew(void)
{
    run_200_m_until_finished();
    workout_stop(&harness.workout);

    harness.distance_m = 750;
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);
    harness.distance_m = 760;
    harness_feed_moving(6.0f, 125);

    TEST_ASSERT_EQUAL_UINT32(10, harness_status().distance_m);
}

static void test_belt_start_at_min_sends_nothing(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);
    harness_feed_standing(1.6f, 0);
    harness_feed_moving(1.6f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
    TEST_ASSERT_TRUE(harness_status().has_target);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 1.6f, harness_status().target_kmh);
}

static void test_lagging_telemetry_after_regulator_command_is_not_manual(void)
{
    // A step well above the 0.3 km/h manual-change threshold: one cycle at error 37 gives 0.93 km/h
    hr_reg_params_t big_step_params = HR_REG_DEFAULT_PARAMS;
    big_step_params.ki_kmh_per_bpm_s = 0.005f;
    big_step_params.step_in_range_kmh = 1.0f;
    big_step_params.step_out_of_range_kmh = 1.0f;
    big_step_params.command_gap_ms = 5000;
    workout_init(&harness.workout, &harness_io, &big_step_params);
    harness_run_with_confirmed_target(6.0f);
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    for (uint32_t waited_ms = 0; harness.speed_command_count == commands_before && waited_ms < 2 * big_step_params.cycle_ms;
         waited_ms += HARNESS_FEED_PERIOD_MS) {
        harness_feed_moving(6.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    float commanded_kmh = harness.speed_commands[commands_before].speed_kmh;
    TEST_ASSERT_GREATER_THAN_FLOAT(0.45f, commanded_kmh - 6.0f);
    TEST_ASSERT_FALSE(harness.speed_commands[commands_before].safety);

    for (int second = 0; second < 3; second++) {
        harness_feed_moving(6.0f, 90);
    }
    harness_feed_moving(commanded_kmh, 90);

    TEST_ASSERT_EQUAL_INT(logs_before, harness.log_count);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, commanded_kmh, harness_status().target_kmh);
}

static void test_regulator_speeds_up_when_hr_below_range(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 3.0f);

    for (int second = 0; second < 15; second++) {
        harness_feed_moving(harness.speed_command_count == 0 ? 3.0f : harness.speed_commands[harness.speed_command_count - 1].speed_kmh, 90);
    }

    TEST_ASSERT_GREATER_THAN_INT(0, harness.speed_command_count);
    TEST_ASSERT_GREATER_THAN_FLOAT(3.0f, harness.speed_commands[0].speed_kmh);
    TEST_ASSERT_FALSE(harness.speed_commands[0].safety);
}

// KA-11
static void test_time_up_finishes_with_min(void)
{
    harness_run_until_finished();

    TEST_ASSERT_EQUAL_UINT32(0, harness_status().remaining_s);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 1.6f, false);

    for (int second = 0; second < 60; second++) {
        harness_feed_moving(5.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
}

// KA-21
static void test_disconnect_while_running_logs_error(void)
{
    const char *belt_may_run = "Utracono bieżnię w trakcie treningu — pas może dalej jechać";
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 3.0f);

    workout_on_disconnect(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_INT(1, harness.log_count);
    harness_assert_last_log('E', belt_may_run);

    harness_run_until_finished();
    int logs_before = harness.log_count;

    workout_on_disconnect(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('E', belt_may_run);
}

static void test_disconnect_while_armed_logs_info(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);

    workout_on_disconnect(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    harness_assert_last_log('I', "Utracono bieżnię przed startem treningu");
}

// KA-22: the stop counts from the first packet with speed 0
static void test_belt_stopped_for_10s_ends_workout(void)
{
    harness_run_with_confirmed_target(6.0f);
    // Fresh samples below the range: a regulator stepping at speed 0 would speed up
    harness_feed_moving(6.0f, 90);
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    // 10 packets one second apart: 9 s since the first one
    for (int packet = 0; packet < 10; packet++) {
        harness_feed_standing(0.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);

    harness_feed_standing(0.0f, 90);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('I', "Pas zatrzymany — koniec treningu");
    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
}

// KA-24
static void test_manual_speed_change_is_adopted(void)
{
    harness_run_with_confirmed_target(6.0f);
    int commands_before = harness.speed_command_count;

    harness_feed_moving(7.0f, 0);

    harness_assert_last_log('I', "Ręczna zmiana prędkości: 7.0 km/h");
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, 7.0f, harness_status().target_kmh);
    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);

    for (int second = 0; second < 3; second++) {
        harness_feed_moving(7.0f, 90);
    }

    TEST_ASSERT_GREATER_THAN_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_GREATER_THAN_FLOAT(7.0f, harness.speed_commands[commands_before].speed_kmh);
}

// KA-6: without the resync the regulator would turn back towards the speed before the change
static void test_manual_change_resyncs_regulator(void)
{
    harness_run_with_confirmed_target(6.0f);
    // In the +-2 bpm zone around the middle 127: the regulator setpoint stays exactly 6.0
    for (int second = 0; second < 10; second++) {
        harness_feed_moving(6.0f, 126);
    }
    int commands_before = harness.speed_command_count;

    harness_feed_moving(7.0f, 120);
    for (int second = 0; second < 60; second++) {
        bool commanded = harness.speed_command_count > commands_before;
        harness_feed_moving(commanded ? harness.speed_commands[harness.speed_command_count - 1].speed_kmh : 7.0f, 120);
    }

    TEST_ASSERT_GREATER_THAN_INT(commands_before, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 7.1f, false);
}

// KA-29
static void test_console_below_min_is_not_raised(void)
{
    // A 0.5 km/h step from 1.2 could reach 1.7 depending on the cycle phase
    hr_reg_params_t small_step_params = HR_REG_DEFAULT_PARAMS;
    small_step_params.step_out_of_range_kmh = 0.3f;
    workout_init(&harness.workout, &harness_io, &small_step_params);
    harness_run_with_confirmed_target(2.0f);
    int commands_before = harness.speed_command_count;

    harness_feed_moving(1.2f, 0);

    harness_assert_last_log('I', "Ręczna zmiana prędkości: 1.2 km/h");

    for (int second = 0; second < 15; second++) {
        harness_feed_moving(1.2f, 125);
    }

    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);

    for (int second = 0; second < 30 && harness.speed_command_count == commands_before; second++) {
        harness_feed_moving(1.2f, 90);
    }

    TEST_ASSERT_GREATER_THAN_INT(commands_before, harness.speed_command_count);
    float first_raise_kmh = harness.speed_commands[commands_before].speed_kmh;
    TEST_ASSERT_GREATER_THAN_FLOAT(1.2f, first_raise_kmh);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(1.7f, first_raise_kmh);
    // A floor left at speed_min_kmh would lift the first command to 1.6
    TEST_ASSERT_LESS_THAN_FLOAT(1.6f, first_raise_kmh);
}

static void test_idle_status_has_no_target(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_FALSE(harness_status().has_target);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_valid_plan_arms_workout);
    RUN_TEST(test_start_rejects_low_not_below_high);
    RUN_TEST(test_start_rejects_high_above_hr_max);
    RUN_TEST(test_start_rejects_duration_outside_60_7200);
    RUN_TEST(test_start_without_control_is_refused);
    RUN_TEST(test_start_while_active_is_refused);
    RUN_TEST(test_armed_waits_while_belt_stands);
    RUN_TEST(test_armed_waits_until_elapsed_exceeds_first_telemetry);
    RUN_TEST(test_belt_start_keeps_console_speed);
    RUN_TEST(test_status_has_plan_duration);
    RUN_TEST(test_status_has_workout_name);
    RUN_TEST(test_distance_counts_from_workout_start);
    RUN_TEST(test_distance_is_zero_until_belt_starts);
    RUN_TEST(test_distance_freezes_when_workout_ends);
    RUN_TEST(test_next_workout_counts_distance_anew);
    RUN_TEST(test_belt_start_at_min_sends_nothing);
    RUN_TEST(test_lagging_telemetry_after_regulator_command_is_not_manual);
    RUN_TEST(test_regulator_speeds_up_when_hr_below_range);
    RUN_TEST(test_time_up_finishes_with_min);
    RUN_TEST(test_disconnect_while_running_logs_error);
    RUN_TEST(test_disconnect_while_armed_logs_info);
    RUN_TEST(test_belt_stopped_for_10s_ends_workout);
    RUN_TEST(test_manual_speed_change_is_adopted);
    RUN_TEST(test_manual_change_resyncs_regulator);
    RUN_TEST(test_console_below_min_is_not_raised);
    RUN_TEST(test_idle_status_has_no_target);
    return UNITY_END();
}
