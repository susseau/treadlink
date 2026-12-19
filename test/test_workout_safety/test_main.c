#include <stdio.h>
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

static void feed_moving_for(int seconds, float speed_kmh, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_moving(speed_kmh, hr_bpm);
    }
}

static void feed_standing_for(int seconds, float speed_kmh, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_standing(speed_kmh, hr_bpm);
    }
}

// One second in which the treadmill sends nothing
static void pass_one_second_without_packet(void)
{
    harness.now_ms += HARNESS_FEED_PERIOD_MS;
    workout_tick(&harness.workout, harness.now_ms);
}

// Running at 6.0 km/h with a confirmed target and the last heart rate 125, 4 s into the plan
static void run_at_6_kmh(void)
{
    harness_run_with_confirmed_target(6.0f);
    harness_feed_moving(6.0f, 125);
}

// 10 s at 6.0 km/h in the +-2 bpm zone around the middle 127: the regulator setpoint is exactly 6.0
static void settle_regulator_at_6_kmh(void)
{
    harness_run_with_confirmed_target(6.0f);
    feed_moving_for(10, 6.0f, 125);
}

// The first regulator command after the return to running, with the console at 4.0 km/h
static float first_command_back_at_4_kmh(void)
{
    int commands_before = harness.speed_command_count;

    feed_moving_for(60, 4.0f, 133);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    TEST_ASSERT_GREATER_THAN_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_FALSE(harness.speed_commands[commands_before].safety);
    return harness.speed_commands[commands_before].speed_kmh;
}

// 19 s into the plan
static void enter_hr_lost(void)
{
    run_at_6_kmh();
    feed_moving_for(15, 6.0f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
}

static void enter_hr_high(void)
{
    run_at_6_kmh();
    harness_feed_moving(6.0f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
}

static void finish_at_4_kmh(void)
{
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 4.0f);
    feed_moving_for(60, 4.0f, 125);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
}

// One-minute plan at 1.6 km/h that enters hr_high 30 s after the belt start
static void enter_hr_high_30s_into_one_minute_plan(void)
{
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 1.6f);
    feed_moving_for(29, 1.6f, 125);
    harness_feed_moving(1.6f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
}

// Stop 61 s into the ten-minute plan: hr_high entered after 1 s at 1.6 km/h, 60 s above the maximum
static void reach_stopped(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.6f);
    feed_moving_for(61, 1.6f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
}

static void assert_disconnect_ends_workout(void)
{
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    workout_on_disconnect(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('E', "Utracono bieżnię w trakcie treningu — pas może dalej jechać");
    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
}

static void assert_standing_belt_ends_workout(workout_state_t state_before)
{
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    // 10 packets one second apart: 9 s since the first one
    feed_standing_for(10, 0.0f, 0);

    TEST_ASSERT_EQUAL_INT(state_before, harness_status().state);

    harness_feed_standing(0.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('I', "Pas zatrzymany — koniec treningu");
    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
}

// KA-9
static void test_zero_hr_for_15s_enters_hr_lost(void)
{
    run_at_6_kmh();
    int commands_before = harness.speed_command_count;

    feed_moving_for(14, 6.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);

    harness_feed_moving(6.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 1.6f, true);
}

// KA-9: a standing elapsed time at a speed above 0 is a lost heart rate, not a stopped belt
static void test_stalled_elapsed_while_moving_enters_hr_lost(void)
{
    run_at_6_kmh();

    feed_standing_for(15, 6.0f, 130);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
}

// KA-9
static void test_missing_packets_enter_hr_lost(void)
{
    run_at_6_kmh();

    for (int second = 0; second < 15; second++) {
        pass_one_second_without_packet();
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
}

// KA-9
static void test_no_hr_since_belt_start_enters_hr_lost(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 3.0f);

    feed_moving_for(14, 3.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);

    harness_feed_moving(3.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 1.6f, true);
}

// KA-21
static void test_disconnect_in_hr_lost_and_hr_high_goes_idle(void)
{
    enter_hr_lost();
    assert_disconnect_ends_workout();

    enter_hr_high();
    assert_disconnect_ends_workout();
}

// KA-9
static void test_fresh_hr_returns_from_hr_lost_to_running(void)
{
    enter_hr_lost();

    harness_feed_moving(1.6f, 125);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
}

// KA-7: the old setpoint 6.0 would give a first command above 4.0
static void test_return_from_hr_lost_starts_from_telemetry(void)
{
    settle_regulator_at_6_kmh();
    int commands_before = harness.speed_command_count;
    feed_moving_for(15, 6.0f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    harness_assert_speed_command(commands_before, 1.6f, true);

    float first_command_kmh = first_command_back_at_4_kmh();

    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(3.5f, first_command_kmh);
    TEST_ASSERT_LESS_THAN_FLOAT(4.0f, first_command_kmh);
}

// KA-7
static void test_return_from_hr_high_starts_from_telemetry(void)
{
    settle_regulator_at_6_kmh();
    harness_feed_moving(6.0f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);

    float first_command_kmh = first_command_back_at_4_kmh();

    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(3.5f, first_command_kmh);
    TEST_ASSERT_LESS_THAN_FLOAT(4.0f, first_command_kmh);
}

static void test_regulation_paused_in_hr_lost(void)
{
    enter_hr_lost();
    int commands_before = harness.speed_command_count;

    feed_moving_for(60, 6.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
}

// KA-10: the command goes in the telemetry call that brings the heart rate, before any tick
static void test_hr_above_max_slows_to_min_at_once(void)
{
    run_at_6_kmh();
    int commands_before = harness.speed_command_count;
    harness.now_ms += HARNESS_FEED_PERIOD_MS;
    harness.elapsed_s++;
    workout_telemetry_t telemetry = {
        .speed_kmh = 6.0f, .hr_bpm = 180, .elapsed_s = harness.elapsed_s, .has_elapsed = true,
    };

    workout_on_telemetry(&harness.workout, &telemetry, harness.now_ms);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 1.6f, true);
}

// KA-10: the belt still at 6.0 km/h would make a working regulator slow down
static void test_no_regulator_commands_in_hr_high(void)
{
    enter_hr_high();
    int commands_after_entry = harness.speed_command_count;

    feed_moving_for(30, 6.0f, 180);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    TEST_ASSERT_EQUAL_INT(commands_after_entry, harness.speed_command_count);
}

// KA-10
static void test_hr_high_stops_60s_after_min_confirmed(void)
{
    enter_hr_high();

    // The first packet confirms the minimum, 59 more follow
    feed_moving_for(60, 1.6f, 180);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);

    harness_feed_moving(1.6f, 180);

    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
}

static void test_hr_high_without_command_counts_from_entry(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.6f);
    harness_feed_moving(1.6f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);

    feed_moving_for(59, 1.6f, 180);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);

    harness_feed_moving(1.6f, 180);

    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
}

// KA-10
static void test_hr_back_to_max_returns_to_running(void)
{
    enter_hr_high();
    feed_moving_for(30, 1.6f, 180);

    harness_feed_moving(1.6f, 175);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);

    feed_moving_for(60, 1.6f, 175);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
}

// KA-10
static void test_hr_lost_in_hr_high_cancels_stop(void)
{
    enter_hr_high();
    harness_feed_moving(1.6f, 180);

    feed_moving_for(15, 1.6f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);

    feed_moving_for(120, 1.6f, 0);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
}

// KA-11
static void test_countdown_runs_in_hr_lost_and_hr_high(void)
{
    enter_hr_lost();
    TEST_ASSERT_EQUAL_UINT32(581, harness_status().remaining_s);

    feed_moving_for(20, 6.0f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    feed_moving_for(20, 6.0f, 180);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(541, harness_status().remaining_s);
}

// KA-11
static void test_time_up_in_hr_lost_finishes(void)
{
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 1.6f);
    feed_moving_for(15, 1.6f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);

    feed_moving_for(45, 1.6f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().remaining_s);
}

// KA-11: a normal command would replace the safety one in the queue and end its retries
static void test_time_up_with_hr_lost_keeps_safety_command(void)
{
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 6.0f);
    feed_moving_for(45, 6.0f, 125);

    feed_moving_for(15, 6.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    harness_assert_speed_command(harness.speed_command_count - 1, 1.6f, true);
}

// KA-11
static void test_time_up_in_hr_high_keeps_stop_timer(void)
{
    enter_hr_high_30s_into_one_minute_plan();

    feed_moving_for(30, 1.6f, 180);

    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().remaining_s);

    feed_moving_for(29, 1.6f, 180);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);

    harness_feed_moving(1.6f, 180);

    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
}

// KA-11
static void test_leaving_hr_high_after_time_up_finishes(void)
{
    enter_hr_high_30s_into_one_minute_plan();
    feed_moving_for(30, 1.6f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);

    harness_feed_moving(1.6f, 170);

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(0, harness_status().remaining_s);
    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
}

// KA-26
static void test_console_speed_over_max_clamped(void)
{
    run_at_6_kmh();
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    feed_moving_for(3, 13.0f, 125);

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 11.0f, true);
    // The only new entry: no "Ręczna zmiana" next to it
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('W', "Prędkość z konsoli 13.0 km/h ponad limitem — ustawiam 11.0 km/h");

    harness_feed_moving(11.0f, 125);
    harness_feed_moving(13.0f, 125);

    TEST_ASSERT_EQUAL_INT(commands_before + 2, harness.speed_command_count);
    harness_assert_speed_command(commands_before + 1, 11.0f, true);
}

// After the clamp the regulator steps from the clamped speed, not from its old setpoint
static void test_regulator_resyncs_after_console_clamp(void)
{
    settle_regulator_at_6_kmh();
    int commands_before = harness.speed_command_count;
    harness_feed_moving(13.0f, 126);

    feed_moving_for(60, 11.0f, 120);

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 11.0f, true);
}

static void test_belt_start_above_max_is_clamped(void)
{
    harness_start_workout(&HARNESS_TEN_MINUTE_PLAN);
    harness_feed_standing(13.0f, 0);
    harness_feed_moving(13.0f, 0);

    harness_feed_moving(13.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 11.0f, true);
    harness_assert_last_log('W', "Prędkość z konsoli 13.0 km/h ponad limitem — ustawiam 11.0 km/h");
}

static void test_console_one_step_over_max_clamped(void)
{
    harness_run_with_confirmed_target(11.0f);
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    // 6.84 mph, the echo of the limit in mph mode
    harness_feed_moving(11.008f, 125);

    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(logs_before, harness.log_count);

    harness_feed_moving(11.1f, 125);

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 11.0f, true);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('W', "Prędkość z konsoli 11.1 km/h ponad limitem — ustawiam 11.0 km/h");
}

// KA-30
static void test_console_below_min_not_raised_on_safety_entries(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.2f);
    feed_moving_for(15, 1.2f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    workout_stop(&harness.workout);

    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.2f);
    harness_feed_moving(1.2f, 180);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    workout_stop(&harness.workout);

    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 1.2f);
    feed_moving_for(60, 1.2f, 125);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
}

// KA-31
static void test_finished_keeps_hr_protection(void)
{
    finish_at_4_kmh();
    int commands_before = harness.speed_command_count;

    harness_feed_moving(4.0f, 180);

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 1.6f, true);

    feed_moving_for(59, 4.0f, 180);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);

    harness_feed_moving(4.0f, 180);

    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
}

// KA-31
static void test_finished_clamps_console_overspeed(void)
{
    finish_at_4_kmh();
    int commands_before = harness.speed_command_count;

    harness_feed_moving(13.0f, 125);

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 11.0f, true);
}

// KA-10, KA-26
static void test_hr_high_console_overspeed_clamps_to_max(void)
{
    enter_hr_high();
    harness_feed_moving(1.6f, 180);
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    feed_moving_for(3, 13.0f, 180);

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 11.0f, true);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('W', "Prędkość z konsoli 13.0 km/h ponad limitem — ustawiam 11.0 km/h");
}

static void test_hr_high_console_raise_is_not_fought(void)
{
    enter_hr_high();
    harness_feed_moving(1.6f, 180);
    int commands_before = harness.speed_command_count;
    int logs_before = harness.log_count;

    feed_moving_for(30, 5.0f, 180);

    TEST_ASSERT_EQUAL_INT(commands_before, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, harness.log_count);
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 5.0 km/h");

    feed_moving_for(29, 5.0f, 180);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);

    harness_feed_moving(5.0f, 180);

    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
}

// KA-31
static void test_finished_hr_loss_cancels_stop(void)
{
    finish_at_4_kmh();
    harness_feed_moving(4.0f, 180);

    feed_moving_for(120, 4.0f, 0);

    TEST_ASSERT_EQUAL_INT(0, harness.stop_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
}

// KA-22, KA-31
static void test_belt_stopped_ends_workout_in_safety_states(void)
{
    finish_at_4_kmh();
    assert_standing_belt_ends_workout(WORKOUT_FINISHED);

    enter_hr_lost();
    assert_standing_belt_ends_workout(WORKOUT_HR_LOST);

    enter_hr_high();
    assert_standing_belt_ends_workout(WORKOUT_HR_HIGH);
}

// KA-31
static void test_finished_hr_protection_sends_min_once(void)
{
    finish_at_4_kmh();
    int commands_before = harness.speed_command_count;

    feed_moving_for(5, 4.0f, 180);

    TEST_ASSERT_EQUAL_INT(commands_before + 1, harness.speed_command_count);
    harness_assert_speed_command(commands_before, 1.6f, true);
}

static void test_stopped_survives_disconnect_until_stop(void)
{
    reach_stopped();

    workout_on_disconnect(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);

    workout_stop(&harness.workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
}

static void test_stopped_status_keeps_remaining_at_stop(void)
{
    reach_stopped();
    TEST_ASSERT_EQUAL_UINT32(539, harness_status().remaining_s);

    feed_standing_for(30, 0.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
    TEST_ASSERT_EQUAL_UINT32(539, harness_status().remaining_s);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_zero_hr_for_15s_enters_hr_lost);
    RUN_TEST(test_stalled_elapsed_while_moving_enters_hr_lost);
    RUN_TEST(test_missing_packets_enter_hr_lost);
    RUN_TEST(test_no_hr_since_belt_start_enters_hr_lost);
    RUN_TEST(test_disconnect_in_hr_lost_and_hr_high_goes_idle);
    RUN_TEST(test_fresh_hr_returns_from_hr_lost_to_running);
    RUN_TEST(test_return_from_hr_lost_starts_from_telemetry);
    RUN_TEST(test_return_from_hr_high_starts_from_telemetry);
    RUN_TEST(test_regulation_paused_in_hr_lost);
    RUN_TEST(test_hr_above_max_slows_to_min_at_once);
    RUN_TEST(test_no_regulator_commands_in_hr_high);
    RUN_TEST(test_hr_high_stops_60s_after_min_confirmed);
    RUN_TEST(test_hr_high_without_command_counts_from_entry);
    RUN_TEST(test_hr_back_to_max_returns_to_running);
    RUN_TEST(test_hr_lost_in_hr_high_cancels_stop);
    RUN_TEST(test_countdown_runs_in_hr_lost_and_hr_high);
    RUN_TEST(test_time_up_in_hr_lost_finishes);
    RUN_TEST(test_time_up_with_hr_lost_keeps_safety_command);
    RUN_TEST(test_time_up_in_hr_high_keeps_stop_timer);
    RUN_TEST(test_leaving_hr_high_after_time_up_finishes);
    RUN_TEST(test_console_speed_over_max_clamped);
    RUN_TEST(test_regulator_resyncs_after_console_clamp);
    RUN_TEST(test_belt_start_above_max_is_clamped);
    RUN_TEST(test_console_one_step_over_max_clamped);
    RUN_TEST(test_console_below_min_not_raised_on_safety_entries);
    RUN_TEST(test_finished_keeps_hr_protection);
    RUN_TEST(test_finished_clamps_console_overspeed);
    RUN_TEST(test_hr_high_console_overspeed_clamps_to_max);
    RUN_TEST(test_hr_high_console_raise_is_not_fought);
    RUN_TEST(test_finished_hr_loss_cancels_stop);
    RUN_TEST(test_belt_stopped_ends_workout_in_safety_states);
    RUN_TEST(test_finished_hr_protection_sends_min_once);
    RUN_TEST(test_stopped_survives_disconnect_until_stop);
    RUN_TEST(test_stopped_status_keeps_remaining_at_stop);
    return UNITY_END();
}
