#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "hr_regulator.h"
#include "workout_harness.h"

harness_state_t harness;

const workout_limits_t HARNESS_LIMITS = { .speed_max_kmh = 11.0f, .speed_min_kmh = 1.6f, .hr_max_bpm = 175 };
const workout_plan_t HARNESS_TEN_MINUTE_PLAN = {
    .steps = { { .hr_low = 117, .hr_high = 137, .duration_s = 600 } }, .step_count = 1,
};
const workout_plan_t HARNESS_ONE_MINUTE_PLAN = {
    .steps = { { .hr_low = 117, .hr_high = 137, .duration_s = 60 } }, .step_count = 1,
};

static void record_speed_command(harness_speed_command_t command)
{
    if (harness.speed_command_count < HARNESS_MAX_RECORDED) {
        harness.speed_commands[harness.speed_command_count] = command;
    }
    harness.speed_command_count++;
}

static void fake_regulate_speed(float speed_kmh, void *ctx)
{
    (void)ctx;
    record_speed_command((harness_speed_command_t){ .speed_kmh = speed_kmh, .safety = false });
}

static void fake_protect_speed(float speed_kmh, void *ctx)
{
    (void)ctx;
    record_speed_command((harness_speed_command_t){ .speed_kmh = speed_kmh, .safety = true });
}

static void fake_stop(void *ctx)
{
    (void)ctx;
    harness.stop_count++;
}

static void fake_log(char level, const char *text, void *ctx)
{
    (void)ctx;
    if (harness.log_count < HARNESS_MAX_RECORDED) {
        harness.log_levels[harness.log_count] = level;
        snprintf(harness.log_texts[harness.log_count], HARNESS_LOG_TEXT_SIZE, "%s", text);
    }
    harness.log_count++;
}

static void fake_trace(const workout_trace_sample_t *sample, void *ctx)
{
    (void)ctx;
    if (harness.trace_row_count < HARNESS_MAX_TRACE_ROWS) {
        harness.trace_rows[harness.trace_row_count] = *sample;
    }
    harness.trace_row_count++;
}

static void fake_lifecycle(workout_lifecycle_t event, void *ctx)
{
    (void)ctx;
    if (harness.lifecycle_event_count < HARNESS_MAX_RECORDED) {
        harness.lifecycle_events[harness.lifecycle_event_count] = event;
    }
    harness.lifecycle_event_count++;
}

const workout_io_t harness_io = {
    .regulate_speed = fake_regulate_speed, .protect_speed = fake_protect_speed,
    .stop = fake_stop, .log = fake_log,
    .trace = fake_trace, .lifecycle = fake_lifecycle, .ctx = NULL,
};

workout_plan_t harness_one_step_plan(int hr_low, int hr_high, int duration_s)
{
    return (workout_plan_t){
        .steps = { { .hr_low = hr_low, .hr_high = hr_high, .duration_s = duration_s } }, .step_count = 1,
    };
}

void harness_reset(void)
{
    memset(&harness, 0, sizeof(harness));
    harness.now_ms = 1000;
    workout_init(&harness.workout, &harness_io, &HR_REG_DEFAULT_PARAMS);
}

void harness_load_memory_point(speed_point_t point)
{
    hr_speed_memory_t memory = { 0 };
    hr_speed_memory_put(&memory, point);
    workout_load_memory(&harness.workout, &memory);
}

workout_start_result_t harness_start_workout(const workout_plan_t *plan)
{
    return workout_start(&harness.workout, plan, &HARNESS_LIMITS, true, harness.now_ms);
}

workout_status_t harness_status(void)
{
    return workout_get_status(&harness.workout, harness.now_ms);
}

static void pass_one_second(float speed_kmh, uint8_t hr_bpm)
{
    harness.now_ms += HARNESS_FEED_PERIOD_MS;
    workout_telemetry_t telemetry = {
        .speed_kmh = speed_kmh, .hr_bpm = hr_bpm, .elapsed_s = harness.elapsed_s, .has_elapsed = true,
        .distance_m = harness.distance_m, .belt_stopped = harness.belt_stopped,
    };
    workout_on_telemetry(&harness.workout, &telemetry, harness.now_ms);
    workout_tick(&harness.workout, harness.now_ms);
}

// One second with the belt moving: the treadmill's elapsed time grows
void harness_feed_moving(float speed_kmh, uint8_t hr_bpm)
{
    harness.elapsed_s++;
    pass_one_second(speed_kmh, hr_bpm);
}

// One second with the belt standing: the treadmill's elapsed time stays
void harness_feed_standing(float speed_kmh, uint8_t hr_bpm)
{
    pass_one_second(speed_kmh, hr_bpm);
}

void harness_start_running(const workout_plan_t *plan, float speed_kmh)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, harness_start_workout(plan));
    harness_feed_standing(speed_kmh, 0);
    harness_feed_moving(speed_kmh, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
}

void harness_feed_one_minute_plan_to_its_end(void)
{
    for (int second = 0; second < 60; second++) {
        harness_feed_moving(5.0f, 125);
    }
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
}

void harness_run_until_finished(void)
{
    harness_start_running(&HARNESS_ONE_MINUTE_PLAN, 5.0f);
    harness_feed_one_minute_plan_to_its_end();
}

// Above hr_max 175 at the minimum speed: the Stop goes after 60 s
void harness_run_until_stopped_by_high_hr(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 1.6f);
    for (int second = 0; second < 62 && harness.stop_count == 0; second++) {
        harness_feed_moving(1.6f, 180);
    }
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
    TEST_ASSERT_EQUAL_INT(1, harness.stop_count);
}

// The belt starts at the chosen speed and the workout adopts it as a confirmed target
void harness_run_with_confirmed_target(float target_kmh)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, target_kmh);
    harness_feed_moving(target_kmh, 0);
    harness_feed_moving(target_kmh, 0);
    harness_feed_moving(target_kmh, 0);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, target_kmh, harness_status().target_kmh);
}

void harness_assert_speed_command(int index, float speed_kmh, bool safety)
{
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, speed_kmh, harness.speed_commands[index].speed_kmh);
    TEST_ASSERT_EQUAL_INT(safety, harness.speed_commands[index].safety);
}

void harness_assert_last_log(char level, const char *text)
{
    TEST_ASSERT_GREATER_THAN_INT(0, harness.log_count);
    TEST_ASSERT_EQUAL_CHAR(level, harness.log_levels[harness.log_count - 1]);
    TEST_ASSERT_EQUAL_STRING(text, harness.log_texts[harness.log_count - 1]);
}
