#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "hr_regulator.h"
#include "workout.h"
#include "workout_trace.h"

#define FLOAT_TOLERANCE 0.001f
#define MAX_RECORDED 16
#define LOG_TEXT_SIZE 96
#define FEED_PERIOD_MS 1000
#define MAX_TRACE_ROWS 160

typedef struct {
    float speed_kmh;
    bool safety;
} recorded_speed_t;

static const workout_limits_t LIMITS = { .speed_max_kmh = 11.0f, .speed_min_kmh = 1.6f, .hr_max_bpm = 175 };
static const workout_plan_t TEN_MINUTE_PLAN = { .hr_low = 117, .hr_high = 137, .duration_s = 600 };
static const workout_plan_t ONE_MINUTE_PLAN = { .hr_low = 117, .hr_high = 137, .duration_s = 60 };

static workout_t workout;
static uint32_t now_ms;
static uint16_t elapsed_s;
static recorded_speed_t speed_commands[MAX_RECORDED];
static int speed_command_count;
static int stop_count;
static char log_levels[MAX_RECORDED];
static char log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
static int log_count;
static workout_trace_row_t trace_rows[MAX_TRACE_ROWS];
static int trace_row_count;
static workout_lifecycle_t lifecycle_events[MAX_RECORDED];
static int lifecycle_event_count;

static void fake_set_speed(float speed_kmh, bool safety, void *ctx)
{
    (void)ctx;
    if (speed_command_count < MAX_RECORDED) {
        speed_commands[speed_command_count] = (recorded_speed_t){ .speed_kmh = speed_kmh, .safety = safety };
    }
    speed_command_count++;
}

static void fake_stop(void *ctx)
{
    (void)ctx;
    stop_count++;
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

static void fake_trace(const workout_trace_row_t *row, void *ctx)
{
    (void)ctx;
    if (trace_row_count < MAX_TRACE_ROWS) {
        trace_rows[trace_row_count] = *row;
    }
    trace_row_count++;
}

static void fake_lifecycle(workout_lifecycle_t event, void *ctx)
{
    (void)ctx;
    if (lifecycle_event_count < MAX_RECORDED) {
        lifecycle_events[lifecycle_event_count] = event;
    }
    lifecycle_event_count++;
}

static const workout_io_t fake_io = {
    .set_speed = fake_set_speed, .stop = fake_stop, .log = fake_log,
    .trace = fake_trace, .lifecycle = fake_lifecycle, .ctx = NULL,
};

void setUp(void)
{
    memset(speed_commands, 0, sizeof(speed_commands));
    speed_command_count = 0;
    stop_count = 0;
    log_count = 0;
    memset(trace_rows, 0, sizeof(trace_rows));
    trace_row_count = 0;
    lifecycle_event_count = 0;
    now_ms = 1000;
    elapsed_s = 0;
    workout_init(&workout, &fake_io, &HR_REG_DEFAULT_PARAMS);
}

void tearDown(void) {}

static workout_start_result_t start_workout(const workout_plan_t *plan)
{
    return workout_start(&workout, plan, &LIMITS, true, now_ms);
}

static workout_status_t status(void)
{
    return workout_get_status(&workout, now_ms);
}

static void pass_one_second(float speed_kmh, uint8_t hr_bpm)
{
    now_ms += FEED_PERIOD_MS;
    workout_telemetry_t telemetry = {
        .speed_kmh = speed_kmh, .hr_bpm = hr_bpm, .elapsed_s = elapsed_s, .has_elapsed = true,
    };
    workout_on_telemetry(&workout, &telemetry, now_ms);
    workout_tick(&workout, now_ms);
}

// One second with the belt moving: the treadmill's elapsed time grows
static void feed_moving(float speed_kmh, uint8_t hr_bpm)
{
    elapsed_s++;
    pass_one_second(speed_kmh, hr_bpm);
}

// One second with the belt standing: the treadmill's elapsed time stays
static void feed_standing(float speed_kmh, uint8_t hr_bpm)
{
    pass_one_second(speed_kmh, hr_bpm);
}

static void start_running(const workout_plan_t *plan, float speed_kmh)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, start_workout(plan));
    feed_standing(speed_kmh, 0);
    feed_moving(speed_kmh, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, status().state);
}

// The belt starts at the chosen speed and the workout adopts it as a confirmed target
static void run_with_confirmed_target(float target_kmh)
{
    start_running(&TEN_MINUTE_PLAN, target_kmh);
    feed_moving(target_kmh, 0);
    feed_moving(target_kmh, 0);
    feed_moving(target_kmh, 0);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, target_kmh, status().target_kmh);
}

static void run_until_finished(void)
{
    start_running(&ONE_MINUTE_PLAN, 5.0f);
    for (int second = 0; second < 60; second++) {
        feed_moving(5.0f, 125);
    }
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, status().state);
}

static void assert_speed_command(int index, float speed_kmh, bool safety)
{
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_kmh, speed_commands[index].speed_kmh);
    TEST_ASSERT_EQUAL_INT(safety, speed_commands[index].safety);
}

static int count_rows_in_state(const char *state)
{
    int count = 0;
    for (int index = 0; index < trace_row_count && index < MAX_TRACE_ROWS; index++) {
        if (strcmp(trace_rows[index].state, state) == 0) count++;
    }
    return count;
}

static int count_rows_with_increments_outside_running(void)
{
    int count = 0;
    for (int index = 0; index < trace_row_count && index < MAX_TRACE_ROWS; index++) {
        bool running = strcmp(trace_rows[index].state, "running") == 0;
        if (!running && trace_rows[index].has_increments) count++;
    }
    return count;
}

static void assert_lifecycle_started_then_ended(void)
{
    TEST_ASSERT_EQUAL_INT(2, lifecycle_event_count);
    TEST_ASSERT_EQUAL_INT(WORKOUT_LIFECYCLE_STARTED, lifecycle_events[0]);
    TEST_ASSERT_EQUAL_INT(WORKOUT_LIFECYCLE_ENDED, lifecycle_events[1]);
}

static void assert_last_log(char level, const char *text)
{
    TEST_ASSERT_GREATER_THAN_INT(0, log_count);
    TEST_ASSERT_EQUAL_CHAR(level, log_levels[log_count - 1]);
    TEST_ASSERT_EQUAL_STRING(text, log_texts[log_count - 1]);
}

static void test_valid_plan_arms_workout(void)
{
    workout_start_result_t result = start_workout(&TEN_MINUTE_PLAN);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, result);
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status().state);
    TEST_ASSERT_EQUAL_UINT32(600, status().remaining_s);
    TEST_ASSERT_FALSE(status().has_target);
}

// KA-18
static void test_start_rejects_low_not_below_high(void)
{
    workout_plan_t plan = { .hr_low = 137, .hr_high = 137, .duration_s = 600 };

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, start_workout(&plan));
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
}

static void test_start_rejects_high_above_hr_max(void)
{
    workout_plan_t plan = { .hr_low = 117, .hr_high = 180, .duration_s = 600 };

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, start_workout(&plan));
}

static void test_start_rejects_duration_outside_60_7200(void)
{
    workout_plan_t too_short = { .hr_low = 117, .hr_high = 137, .duration_s = 59 };
    workout_plan_t too_long = { .hr_low = 117, .hr_high = 137, .duration_s = 7201 };

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, start_workout(&too_short));
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_INVALID, start_workout(&too_long));
}

static void test_start_without_control_is_refused(void)
{
    workout_start_result_t result = workout_start(&workout, &TEN_MINUTE_PLAN, &LIMITS, false, now_ms);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_NO_CONTROL, result);
}

static void test_start_while_active_is_refused(void)
{
    start_workout(&TEN_MINUTE_PLAN);

    TEST_ASSERT_EQUAL_INT(WORKOUT_START_ACTIVE, start_workout(&TEN_MINUTE_PLAN));
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status().state);
}

static void test_armed_waits_while_belt_stands(void)
{
    start_workout(&TEN_MINUTE_PLAN);

    for (int second = 0; second < 30; second++) {
        feed_standing(0.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status().state);
    TEST_ASSERT_EQUAL_INT(0, speed_command_count);
}

static void test_armed_waits_until_elapsed_exceeds_first_telemetry(void)
{
    elapsed_s = 500;
    start_workout(&TEN_MINUTE_PLAN);
    feed_standing(3.0f, 0);

    // The treadmill resets its elapsed time: 500 -> 0 -> 1
    elapsed_s = 0;
    feed_standing(3.0f, 0);
    feed_moving(3.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status().state);
    TEST_ASSERT_EQUAL_INT(0, speed_command_count);

    elapsed_s = 500;
    feed_moving(3.0f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, status().state);
}

// KA-9
static void test_belt_start_keeps_console_speed(void)
{
    start_workout(&TEN_MINUTE_PLAN);
    feed_standing(6.5f, 0);
    feed_moving(6.5f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, status().state);
    TEST_ASSERT_EQUAL_INT(0, speed_command_count);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 6.5f, status().target_kmh);
    TEST_ASSERT_TRUE(status().has_target);
    TEST_ASSERT_EQUAL_UINT32(600, status().remaining_s);

    for (int second = 0; second < 10; second++) {
        feed_moving(6.5f, 0);
    }

    TEST_ASSERT_EQUAL_UINT32(590, status().remaining_s);
}

static void test_belt_start_at_min_sends_nothing(void)
{
    start_workout(&TEN_MINUTE_PLAN);
    feed_standing(1.6f, 0);
    feed_moving(1.6f, 0);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, status().state);
    TEST_ASSERT_EQUAL_INT(0, speed_command_count);
    TEST_ASSERT_TRUE(status().has_target);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.6f, status().target_kmh);
}

static void test_lagging_telemetry_after_regulator_command_is_not_manual(void)
{
    // A step well above the 0.3 km/h manual-change threshold: one cycle at error 37 gives 0.93 km/h
    hr_reg_params_t big_step_params = HR_REG_DEFAULT_PARAMS;
    big_step_params.ki_kmh_per_bpm_s = 0.005f;
    big_step_params.step_in_range_kmh = 1.0f;
    big_step_params.step_out_of_range_kmh = 1.0f;
    big_step_params.command_gap_ms = 5000;
    workout_init(&workout, &fake_io, &big_step_params);
    run_with_confirmed_target(6.0f);
    int commands_before = speed_command_count;
    int logs_before = log_count;

    for (uint32_t waited_ms = 0; speed_command_count == commands_before && waited_ms < 2 * big_step_params.cycle_ms;
         waited_ms += FEED_PERIOD_MS) {
        feed_moving(6.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(commands_before + 1, speed_command_count);
    float commanded_kmh = speed_commands[commands_before].speed_kmh;
    TEST_ASSERT_GREATER_THAN_FLOAT(0.45f, commanded_kmh - 6.0f);
    TEST_ASSERT_FALSE(speed_commands[commands_before].safety);

    for (int second = 0; second < 3; second++) {
        feed_moving(6.0f, 90);
    }
    feed_moving(commanded_kmh, 90);

    TEST_ASSERT_EQUAL_INT(logs_before, log_count);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, commanded_kmh, status().target_kmh);
}

static void test_regulator_speeds_up_when_hr_below_range(void)
{
    start_running(&TEN_MINUTE_PLAN, 3.0f);

    for (int second = 0; second < 15; second++) {
        feed_moving(speed_command_count == 0 ? 3.0f : speed_commands[speed_command_count - 1].speed_kmh, 90);
    }

    TEST_ASSERT_GREATER_THAN_INT(0, speed_command_count);
    TEST_ASSERT_GREATER_THAN_FLOAT(3.0f, speed_commands[0].speed_kmh);
    TEST_ASSERT_FALSE(speed_commands[0].safety);
}

// KA-11
static void test_time_up_finishes_with_min(void)
{
    run_until_finished();

    TEST_ASSERT_EQUAL_UINT32(0, status().remaining_s);
    TEST_ASSERT_EQUAL_INT(1, speed_command_count);
    assert_speed_command(0, 1.6f, false);

    for (int second = 0; second < 60; second++) {
        feed_moving(5.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(1, speed_command_count);
}

// KA-20
static void test_stop_returns_idle_without_command(void)
{
    start_running(&TEN_MINUTE_PLAN, 3.0f);
    int commands_before = speed_command_count;

    workout_stop(&workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);

    start_workout(&TEN_MINUTE_PLAN);
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status().state);

    workout_stop(&workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    TEST_ASSERT_EQUAL_INT(commands_before, speed_command_count);
    TEST_ASSERT_EQUAL_INT(0, stop_count);
}

// KA-21
static void test_disconnect_while_running_logs_error(void)
{
    const char *belt_may_run = "Utracono bieżnię w trakcie treningu — pas może dalej jechać";
    start_running(&TEN_MINUTE_PLAN, 3.0f);

    workout_on_disconnect(&workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_last_log('E', belt_may_run);

    run_until_finished();
    int logs_before = log_count;

    workout_on_disconnect(&workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, log_count);
    assert_last_log('E', belt_may_run);
}

static void test_disconnect_while_armed_logs_info(void)
{
    start_workout(&TEN_MINUTE_PLAN);

    workout_on_disconnect(&workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    assert_last_log('I', "Utracono bieżnię przed startem treningu");
}

// KA-22: the stop counts from the first packet with speed 0
static void test_belt_stopped_for_10s_ends_workout(void)
{
    run_with_confirmed_target(6.0f);
    // Fresh samples below the range: a regulator stepping at speed 0 would speed up
    feed_moving(6.0f, 90);
    int commands_before = speed_command_count;
    int logs_before = log_count;

    // 10 packets one second apart: 9 s since the first one
    for (int packet = 0; packet < 10; packet++) {
        feed_standing(0.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, status().state);

    feed_standing(0.0f, 90);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    TEST_ASSERT_EQUAL_INT(logs_before + 1, log_count);
    assert_last_log('I', "Pas zatrzymany — koniec treningu");
    TEST_ASSERT_EQUAL_INT(commands_before, speed_command_count);
}

// KA-24
static void test_manual_speed_change_is_adopted(void)
{
    run_with_confirmed_target(6.0f);
    int commands_before = speed_command_count;

    feed_moving(7.0f, 0);

    assert_last_log('I', "Ręczna zmiana prędkości: 7.0 km/h");
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 7.0f, status().target_kmh);
    TEST_ASSERT_EQUAL_INT(commands_before, speed_command_count);

    for (int second = 0; second < 3; second++) {
        feed_moving(7.0f, 90);
    }

    TEST_ASSERT_GREATER_THAN_INT(commands_before, speed_command_count);
    TEST_ASSERT_GREATER_THAN_FLOAT(7.0f, speed_commands[commands_before].speed_kmh);
}

// KA-6: without the resync the regulator would turn back towards the speed before the change
static void test_manual_change_resyncs_regulator(void)
{
    run_with_confirmed_target(6.0f);
    // In the +-2 bpm zone around the middle 127: the regulator setpoint stays exactly 6.0
    for (int second = 0; second < 10; second++) {
        feed_moving(6.0f, 126);
    }
    int commands_before = speed_command_count;

    feed_moving(7.0f, 120);
    for (int second = 0; second < 60; second++) {
        bool commanded = speed_command_count > commands_before;
        feed_moving(commanded ? speed_commands[speed_command_count - 1].speed_kmh : 7.0f, 120);
    }

    TEST_ASSERT_GREATER_THAN_INT(commands_before, speed_command_count);
    assert_speed_command(commands_before, 7.1f, false);
}

// KA-29
static void test_console_below_min_is_not_raised(void)
{
    // A 0.5 km/h step from 1.2 could reach 1.7 depending on the cycle phase
    hr_reg_params_t small_step_params = HR_REG_DEFAULT_PARAMS;
    small_step_params.step_out_of_range_kmh = 0.3f;
    workout_init(&workout, &fake_io, &small_step_params);
    run_with_confirmed_target(2.0f);
    int commands_before = speed_command_count;

    feed_moving(1.2f, 0);

    assert_last_log('I', "Ręczna zmiana prędkości: 1.2 km/h");

    for (int second = 0; second < 15; second++) {
        feed_moving(1.2f, 125);
    }

    TEST_ASSERT_EQUAL_INT(commands_before, speed_command_count);

    for (int second = 0; second < 30 && speed_command_count == commands_before; second++) {
        feed_moving(1.2f, 90);
    }

    TEST_ASSERT_GREATER_THAN_INT(commands_before, speed_command_count);
    float first_raise_kmh = speed_commands[commands_before].speed_kmh;
    TEST_ASSERT_GREATER_THAN_FLOAT(1.2f, first_raise_kmh);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(1.7f, first_raise_kmh);
    // A floor left at speed_min_kmh would lift the first command to 1.6
    TEST_ASSERT_LESS_THAN_FLOAT(1.6f, first_raise_kmh);
}

static void test_idle_status_has_no_target(void)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    TEST_ASSERT_FALSE(status().has_target);
}

// KA-10
static void test_trace_row_every_5_s(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 600; second++) {
        feed_moving(6.0f, 125);
    }

    TEST_ASSERT_GREATER_OR_EQUAL_INT(120, trace_row_count);
    for (int index = 0; index < 120; index++) {
        TEST_ASSERT_EQUAL_UINT16(5 * (index + 1), trace_rows[index].t_s);
        TEST_ASSERT_EQUAL_STRING("running", trace_rows[index].state);
        TEST_ASSERT_EQUAL_UINT16(600, trace_rows[index].speed_001kmh);
        TEST_ASSERT_EQUAL_UINT8(117, trace_rows[index].hr_low);
        TEST_ASSERT_EQUAL_UINT8(125, trace_rows[index].hr_bpm);
    }
}

static void test_trace_continues_in_hr_lost_and_finished(void)
{
    start_running(&ONE_MINUTE_PLAN, 6.0f);
    for (int second = 0; second < 20; second++) {
        feed_moving(6.0f, 125);
    }

    // 20 s without heart rate, then the remaining 20 s of the plan and 10 s after it
    for (int second = 0; second < 50; second++) {
        feed_moving(6.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, status().state);
    TEST_ASSERT_GREATER_THAN_INT(0, count_rows_in_state("hr_lost"));
    TEST_ASSERT_GREATER_THAN_INT(0, count_rows_in_state("finished"));
    TEST_ASSERT_EQUAL_INT(0, count_rows_with_increments_outside_running());
}

static void test_no_trace_in_armed_or_idle(void)
{
    for (int second = 0; second < 5; second++) {
        feed_standing(0.0f, 0);
    }
    start_workout(&TEN_MINUTE_PLAN);

    for (int second = 0; second < 30; second++) {
        feed_standing(0.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, status().state);
    TEST_ASSERT_EQUAL_INT(0, trace_row_count);
}

// KA-13
static void test_lifecycle_started_once_ended_once(void)
{
    run_until_finished();

    // 11 packets one second apart: 10 s since the first one with speed 0
    for (int packet = 0; packet < 11; packet++) {
        feed_standing(0.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    assert_lifecycle_started_then_ended();
}

static void test_lifecycle_ended_on_stop_from_running(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    workout_stop(&workout);

    assert_lifecycle_started_then_ended();
}

static void test_no_lifecycle_when_stopped_in_armed(void)
{
    start_workout(&TEN_MINUTE_PLAN);
    feed_standing(0.0f, 0);

    workout_stop(&workout);

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    TEST_ASSERT_EQUAL_INT(0, lifecycle_event_count);
}

static void test_null_trace_and_lifecycle_are_skipped(void)
{
    const workout_io_t io_without_trace = {
        .set_speed = fake_set_speed, .stop = fake_stop, .log = fake_log, .ctx = NULL,
    };
    workout_init(&workout, &io_without_trace, &HR_REG_DEFAULT_PARAMS);

    run_until_finished();

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, status().state);
    TEST_ASSERT_EQUAL_INT(0, trace_row_count);
    TEST_ASSERT_EQUAL_INT(0, lifecycle_event_count);
}

static void test_trace_row_holds_adopted_console_target(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 5; second++) {
        feed_moving(6.0f, 125);
    }

    TEST_ASSERT_EQUAL_INT(1, trace_row_count);
    TEST_ASSERT_TRUE(trace_rows[0].has_target);
    TEST_ASSERT_EQUAL_UINT16(600, trace_rows[0].target_001kmh);
}

// 6.237 km/h is 623.7: truncation would give 623
static void test_trace_row_rounds_speed(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.237f);

    for (int second = 0; second < 5; second++) {
        feed_moving(6.237f, 125);
    }

    TEST_ASSERT_EQUAL_INT(1, trace_row_count);
    TEST_ASSERT_EQUAL_UINT16(624, trace_rows[0].speed_001kmh);
}

static void test_trace_row_holds_hr_average(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 5; second++) {
        feed_moving(6.0f, 125);
    }

    TEST_ASSERT_EQUAL_INT(1, trace_row_count);
    TEST_ASSERT_TRUE(trace_rows[0].has_hr_avg);
    TEST_ASSERT_EQUAL_UINT16(1250, trace_rows[0].hr_avg_01bpm);
}

// At a steady 90 bpm the error is 127 - 90 = 37: dv_i = 0.003 x 37 x 5 s = 0.555 km/h,
// dv_p = 0 because the error does not change between cycles
static void test_running_trace_row_holds_regulator_increments(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    for (int second = 0; second < 10; second++) {
        feed_moving(6.0f, 90);
    }

    TEST_ASSERT_EQUAL_INT(2, trace_row_count);
    TEST_ASSERT_EQUAL_STRING("running", trace_rows[1].state);
    TEST_ASSERT_TRUE(trace_rows[1].has_increments);
    TEST_ASSERT_EQUAL_INT16(0, trace_rows[1].dv_p_0001kmh);
    TEST_ASSERT_EQUAL_INT16(555, trace_rows[1].dv_i_0001kmh);
}

static void test_lifecycle_ended_on_disconnect_while_running(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    workout_on_disconnect(&workout);

    assert_lifecycle_started_then_ended();
}

static void test_lifecycle_ended_when_hr_high_stops_belt(void)
{
    start_running(&TEN_MINUTE_PLAN, 1.6f);

    // Above hr_max 175 at the minimum speed: the Stop goes after 60 s
    for (int second = 0; second < 62 && stop_count == 0; second++) {
        feed_moving(1.6f, 180);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, status().state);
    TEST_ASSERT_EQUAL_INT(1, stop_count);
    assert_lifecycle_started_then_ended();
}

static void test_lifecycle_ended_when_belt_stands_long_while_running(void)
{
    start_running(&TEN_MINUTE_PLAN, 6.0f);

    // 11 packets one second apart: 10 s since the first one with speed 0
    for (int packet = 0; packet < 11; packet++) {
        feed_standing(0.0f, 0);
    }

    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, status().state);
    assert_lifecycle_started_then_ended();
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
    RUN_TEST(test_belt_start_at_min_sends_nothing);
    RUN_TEST(test_lagging_telemetry_after_regulator_command_is_not_manual);
    RUN_TEST(test_regulator_speeds_up_when_hr_below_range);
    RUN_TEST(test_time_up_finishes_with_min);
    RUN_TEST(test_stop_returns_idle_without_command);
    RUN_TEST(test_disconnect_while_running_logs_error);
    RUN_TEST(test_disconnect_while_armed_logs_info);
    RUN_TEST(test_belt_stopped_for_10s_ends_workout);
    RUN_TEST(test_manual_speed_change_is_adopted);
    RUN_TEST(test_manual_change_resyncs_regulator);
    RUN_TEST(test_console_below_min_is_not_raised);
    RUN_TEST(test_idle_status_has_no_target);
    RUN_TEST(test_trace_row_every_5_s);
    RUN_TEST(test_trace_continues_in_hr_lost_and_finished);
    RUN_TEST(test_no_trace_in_armed_or_idle);
    RUN_TEST(test_lifecycle_started_once_ended_once);
    RUN_TEST(test_lifecycle_ended_on_stop_from_running);
    RUN_TEST(test_no_lifecycle_when_stopped_in_armed);
    RUN_TEST(test_null_trace_and_lifecycle_are_skipped);
    RUN_TEST(test_trace_row_holds_adopted_console_target);
    RUN_TEST(test_trace_row_rounds_speed);
    RUN_TEST(test_trace_row_holds_hr_average);
    RUN_TEST(test_running_trace_row_holds_regulator_increments);
    RUN_TEST(test_lifecycle_ended_on_disconnect_while_running);
    RUN_TEST(test_lifecycle_ended_when_hr_high_stops_belt);
    RUN_TEST(test_lifecycle_ended_when_belt_stands_long_while_running);
    return UNITY_END();
}
