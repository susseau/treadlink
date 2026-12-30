// Speed jump at the start of a workout step; setUp resets the harness, nothing else to clean up.
// Run: pio test -e native -f test_workout_jump
#include <string.h>
#include <unity.h>
#include "workout.h"
#include "workout_harness.h"

#define SPEED_KMH 6.0f
#define HR_BPM 127
#define HR_ABOVE_MAX_BPM 180
#define MIN_SPEED_KMH 1.6f
#define FIRST_STEP_S 60
#define SECOND_STEP_S 120
#define SHORT_STEP_S 30
#define OFF_GRID_MAX_KMH 10.06f
#define TRACE_PERIOD_S 5
#define JUMP_LOG_FRAGMENT "skok do"
#define UNCONFIRMED_JUMP_LOG "Brak potwierdzenia skoku prędkości w 30 s"

// Without a point in the memory near the middle of the range the jump is only estimated
static const speed_point_t FAST_RANGE_POINT = { .hr_bpm = 143.0f, .speed_kmh = 9.2f };

// A 117-137 for 60 s, then B 138-148: at 6.0 km/h the remembered point gives the target
// 9.2 km/h and the boost to 10.8 km/h. T0 in the comments is the tick of the step boundary.
static const workout_plan_t BASE_PLAN = {
    .steps = {
        { .hr_low = 117, .hr_high = 137, .duration_s = FIRST_STEP_S },
        { .hr_low = 138, .hr_high = 148, .duration_s = SECOND_STEP_S },
    },
    .step_count = 2,
};

// A 138-148 for 60 s, then B 115-138: at 9.0 km/h and 143 bpm the jump goes down to 5.7 km/h
static const workout_plan_t DOWN_PLAN = {
    .steps = {
        { .hr_low = 138, .hr_high = 148, .duration_s = FIRST_STEP_S },
        { .hr_low = 115, .hr_high = 138, .duration_s = SECOND_STEP_S },
    },
    .step_count = 2,
};

// The base plan with B cut to 30 s by a third step C 115-138
static const workout_plan_t THREE_STEP_PLAN = {
    .steps = {
        { .hr_low = 117, .hr_high = 137, .duration_s = FIRST_STEP_S },
        { .hr_low = 138, .hr_high = 148, .duration_s = SHORT_STEP_S },
        { .hr_low = 115, .hr_high = 138, .duration_s = 60 },
    },
    .step_count = 3,
};

// Speed the treadmill reports; it follows the last command unless a test holds it
static float belt_kmh;
static bool belt_follows_commands;
static int seen_command_count;

static void remember_only(speed_point_t point)
{
    hr_speed_memory_t memory = { 0 };
    hr_speed_memory_put(&memory, point);
    workout_load_memory(&harness.workout, &memory);
}

static void forget_all_points(void)
{
    hr_speed_memory_t memory = { 0 };
    workout_load_memory(&harness.workout, &memory);
}

void setUp(void)
{
    harness_reset();
    remember_only(FAST_RANGE_POINT);
    belt_kmh = SPEED_KMH;
    belt_follows_commands = true;
    seen_command_count = 0;
}

void tearDown(void) {}

static workout_plan_t base_plan_with_second_range(int hr_low, int hr_high)
{
    workout_plan_t plan = BASE_PLAN;
    plan.steps[1].hr_low = hr_low;
    plan.steps[1].hr_high = hr_high;
    return plan;
}

static void start_running_at(const workout_plan_t *plan, float speed_kmh)
{
    belt_kmh = speed_kmh;
    harness_start_running(plan, speed_kmh);
}

static void start_running_with_speed_max(const workout_plan_t *plan, float speed_kmh, float speed_max_kmh)
{
    workout_limits_t limits = HARNESS_LIMITS;
    limits.speed_max_kmh = speed_max_kmh;
    belt_kmh = speed_kmh;
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK,
                          workout_start(&harness.workout, plan, &limits, true, harness.now_ms));
    harness_feed_standing(speed_kmh, 0);
    harness_feed_moving(speed_kmh, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
}

static void follow_new_command(void)
{
    bool has_new_command = harness.speed_command_count > seen_command_count;
    seen_command_count = harness.speed_command_count;
    if (!has_new_command || !belt_follows_commands) return;

    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.speed_command_count);
    belt_kmh = harness.speed_commands[harness.speed_command_count - 1].speed_kmh;
}

static void feed_seconds(int seconds, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_moving(belt_kmh, hr_bpm);
        follow_new_command();
    }
}

static void feed_standing_seconds(int seconds, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) {
        harness_feed_standing(0.0f, hr_bpm);
        follow_new_command();
    }
}

static void hold_belt_at(float speed_kmh)
{
    belt_kmh = speed_kmh;
    belt_follows_commands = false;
}

static void let_belt_follow_from(float speed_kmh)
{
    belt_kmh = speed_kmh;
    belt_follows_commands = true;
}

// Runs the base plan through the boundary tick: the boost command is out
static void start_base_jump(void)
{
    start_running_at(&BASE_PLAN, SPEED_KMH);
    feed_seconds(FIRST_STEP_S, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 10.8f, false);
}

static const workout_trace_sample_t *trace_row_at(int t_s)
{
    int recorded_count = harness.trace_row_count < HARNESS_MAX_TRACE_ROWS ? harness.trace_row_count
                                                                           : HARNESS_MAX_TRACE_ROWS;
    for (int i = 0; i < recorded_count; i++) {
        if (harness.trace_rows[i].t_s == t_s) return &harness.trace_rows[i];
    }
    TEST_FAIL_MESSAGE("no trace row at the expected time");
    return &harness.trace_rows[0];
}

// Times count from the start of the workout, both ends included
static void assert_trace_phase_between(int from_s, int to_s, workout_trace_phase_t phase)
{
    for (int t_s = from_s; t_s <= to_s; t_s += TRACE_PERIOD_S) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(phase, trace_row_at(t_s)->phase, "trace phase");
    }
}

static void assert_no_increments_between(int from_s, int to_s)
{
    for (int t_s = from_s; t_s <= to_s; t_s += TRACE_PERIOD_S) {
        TEST_ASSERT_FALSE_MESSAGE(trace_row_at(t_s)->has_increments, "increments in a jump phase");
    }
}

static void assert_no_jump_log(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.log_count);
    for (int i = 0; i < harness.log_count; i++) {
        TEST_ASSERT_NULL_MESSAGE(strstr(harness.log_texts[i], JUMP_LOG_FRAGMENT), harness.log_texts[i]);
    }
}

static void assert_no_warning_log(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.log_count);
    for (int i = 0; i < harness.log_count; i++) {
        TEST_ASSERT_NOT_EQUAL_CHAR_MESSAGE('W', harness.log_levels[i], harness.log_texts[i]);
    }
}

static void assert_no_command_above(float speed_kmh)
{
    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.speed_command_count);
    for (int i = 0; i < harness.speed_command_count; i++) {
        TEST_ASSERT_LESS_OR_EQUAL_FLOAT(speed_kmh + HARNESS_FLOAT_TOLERANCE, harness.speed_commands[i].speed_kmh);
    }
}

static void assert_no_command_of(float speed_kmh)
{
    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.speed_command_count);
    for (int i = 0; i < harness.speed_command_count; i++) {
        TEST_ASSERT_FLOAT_NOT_WITHIN(HARNESS_FLOAT_TOLERANCE, speed_kmh, harness.speed_commands[i].speed_kmh);
    }
}

// At least one normal command from first_index on, each inside the given speeds
static void assert_regulator_commands_within(int first_index, float low_kmh, float high_kmh)
{
    TEST_ASSERT_GREATER_THAN_INT(first_index, harness.speed_command_count);
    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.speed_command_count);
    for (int i = first_index; i < harness.speed_command_count; i++) {
        TEST_ASSERT_FALSE(harness.speed_commands[i].safety);
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(low_kmh - HARNESS_FLOAT_TOLERANCE, harness.speed_commands[i].speed_kmh);
        TEST_ASSERT_LESS_OR_EQUAL_FLOAT(high_kmh + HARNESS_FLOAT_TOLERANCE, harness.speed_commands[i].speed_kmh);
    }
}

static void assert_status_target(float speed_kmh)
{
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, speed_kmh, harness_status().target_kmh);
}

static void test_boost_then_target_then_regulator(void)
{
    start_base_jump();
    assert_status_target(10.8f);

    feed_seconds(59, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    assert_status_target(10.8f);

    feed_seconds(1, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 9.2f, false);
    assert_status_target(9.2f);

    feed_seconds(14, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);

    feed_seconds(1, HR_BPM);
    TEST_ASSERT_EQUAL_INT(3, harness.speed_command_count);
    harness_assert_speed_command(2, 9.4f, false);
}

// The 8 s average holds the 127 bpm sample of T0 until T0+8
static void test_target_when_average_reaches_center(void)
{
    start_base_jump();

    feed_seconds(8, 143);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);

    feed_seconds(1, 143);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 9.2f, false);
}

static void test_direct_mode_skips_boost(void)
{
    workout_plan_t plan = BASE_PLAN;
    plan.jump = WORKOUT_JUMP_DIRECT;
    start_running_at(&plan, SPEED_KMH);

    feed_seconds(FIRST_STEP_S, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 9.2f, false);

    feed_seconds(74, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);

    feed_seconds(11, HR_BPM);
    assert_trace_phase_between(60, 135, WORKOUT_TRACE_PHASE_TARGET);
    assert_trace_phase_between(140, 145, WORKOUT_TRACE_PHASE_REGULATOR);
}

// The run of 2026-12-29: the estimate was 10.8 km/h, while 7.1 km/h was enough for this range
static void test_estimated_rise_is_limited_and_has_no_boost(void)
{
    forget_all_points();
    start_running_at(&BASE_PLAN, 6.6f);
    hold_belt_at(6.6f);
    feed_seconds(FIRST_STEP_S - 1, 122);
    let_belt_follow_from(6.6f);
    int first_step_command_count = harness.speed_command_count;

    feed_seconds(1, 122);
    TEST_ASSERT_EQUAL_INT(first_step_command_count + 1, harness.speed_command_count);
    harness_assert_speed_command(first_step_command_count, 7.6f, false);
    harness_assert_last_log('I', "Krok 2: skok do 7.6 km/h, źródło: oszacowanie");

    feed_seconds(74, 122);
    TEST_ASSERT_EQUAL_INT(first_step_command_count + 1, harness.speed_command_count);
}

// The middle of 143 bpm is 3 bpm above the average, so the estimate of 6.6 km/h stays below the limit
static void test_small_estimated_rise_is_not_limited(void)
{
    forget_all_points();
    start_running_at(&BASE_PLAN, SPEED_KMH);
    hold_belt_at(SPEED_KMH);
    feed_seconds(FIRST_STEP_S - 1, 140);
    int first_step_command_count = harness.speed_command_count;

    feed_seconds(1, 140);

    TEST_ASSERT_EQUAL_INT(first_step_command_count + 1, harness.speed_command_count);
    harness_assert_speed_command(first_step_command_count, 6.6f, false);
}

static void test_down_goes_straight(void)
{
    start_running_at(&DOWN_PLAN, 9.0f);

    feed_seconds(FIRST_STEP_S, 143);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 5.7f, false);

    feed_seconds(74, 143);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);

    feed_seconds(1, 143);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 5.5f, false);
    assert_trace_phase_between(60, 135, WORKOUT_TRACE_PHASE_TARGET);
}

// The average falls below the center 126.5 at T0+7, so the 15 s of settling end at T0+22
static void test_down_ends_when_average_crosses_center(void)
{
    start_running_at(&DOWN_PLAN, 9.0f);
    feed_seconds(FIRST_STEP_S, 143);

    feed_seconds(21, 120);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);

    feed_seconds(1, 120);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 5.8f, false);
}

// The remembered 8.0 km/h is above the belt speed, so the lower range still boosts
static void test_lower_range_can_boost(void)
{
    remember_only((speed_point_t){ .hr_bpm = 127.0f, .speed_kmh = 8.0f });
    workout_plan_t plan = DOWN_PLAN;
    plan.steps[1].hr_low = 116;
    start_running_at(&plan, SPEED_KMH);
    hold_belt_at(SPEED_KMH);
    feed_seconds(FIRST_STEP_S - 1, 117);
    int first_step_command_count = harness.speed_command_count;

    feed_seconds(1, 117);

    TEST_ASSERT_EQUAL_INT(first_step_command_count + 1, harness.speed_command_count);
    harness_assert_speed_command(first_step_command_count, 9.0f, false);
}

static void test_limit_off_grid_is_never_exceeded(void)
{
    start_running_with_speed_max(&BASE_PLAN, SPEED_KMH, OFF_GRID_MAX_KMH);
    feed_seconds(FIRST_STEP_S, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 10.06f, false);
    feed_seconds(60, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 9.2f, false);
    feed_seconds(59, HR_BPM);
    assert_no_command_above(10.06f);

    setUp();
    remember_only((speed_point_t){ .hr_bpm = 143.0f, .speed_kmh = 11.2f });
    start_running_with_speed_max(&BASE_PLAN, 8.0f, OFF_GRID_MAX_KMH);
    feed_seconds(FIRST_STEP_S, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 10.06f, false);
    feed_seconds(60, HR_BPM);
    assert_status_target(10.06f);
    feed_seconds(59, HR_BPM);
    assert_no_command_above(10.06f);
}

static void test_same_range_has_no_jump(void)
{
    workout_plan_t plan = base_plan_with_second_range(117, 137);
    start_running_at(&plan, SPEED_KMH);

    feed_seconds(FIRST_STEP_S + 30, HR_BPM);

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(0, harness.log_count);
}

static void test_average_at_center_starts_settling(void)
{
    workout_plan_t plan = base_plan_with_second_range(118, 136);
    start_running_at(&plan, SPEED_KMH);

    feed_seconds(FIRST_STEP_S + 30, HR_BPM);

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
    assert_trace_phase_between(60, 75, WORKOUT_TRACE_PHASE_TARGET);
    assert_trace_phase_between(80, 90, WORKOUT_TRACE_PHASE_REGULATOR);
    assert_status_target(6.0f);
    TEST_ASSERT_EQUAL_INT(1, harness.log_count);
    harness_assert_last_log('I', "Krok 2: skok do 6.0 km/h, źródło: oszacowanie");
}

// The boost is still unconfirmed, so the belt already at 9.2 km/h does not mean the target is set
static void test_pending_boost_forces_target_command(void)
{
    start_base_jump();
    hold_belt_at(9.2f);

    feed_seconds(9, 143);

    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 9.2f, false);
}

// The last sample of second 47 is out of the 8 s average at the boundary, hr_lost comes at second 62
static void test_no_jump_without_average(void)
{
    start_running_at(&BASE_PLAN, SPEED_KMH);
    feed_seconds(47, HR_BPM);

    feed_seconds(13, 0);

    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
    assert_no_jump_log();
}

static void test_no_jump_above_console_limit(void)
{
    start_running_at(&BASE_PLAN, SPEED_KMH);
    feed_seconds(57, HR_BPM);
    hold_belt_at(11.5f);

    feed_seconds(8, HR_BPM);

    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, 11.0f, true);
    assert_no_jump_log();
}

static void test_no_jump_when_hr_is_lost_at_boundary(void)
{
    start_running_at(&BASE_PLAN, SPEED_KMH);
    feed_seconds(45, HR_BPM);
    feed_seconds(14, 0);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);

    feed_seconds(1, 0);

    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, MIN_SPEED_KMH, true);
    assert_no_jump_log();
}

static void test_no_jump_when_belt_stands_at_boundary(void)
{
    start_running_at(&BASE_PLAN, SPEED_KMH);
    feed_seconds(56, HR_BPM);

    feed_standing_seconds(9, HR_BPM);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);
    assert_no_jump_log();

    feed_seconds(10, HR_BPM);
    assert_no_command_above(6.5f);
    assert_no_jump_log();
}

static void test_no_jump_in_hr_high(void)
{
    start_running_at(&BASE_PLAN, SPEED_KMH);
    feed_seconds(39, HR_BPM);

    feed_seconds(31, HR_ABOVE_MAX_BPM);

    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    harness_assert_speed_command(0, MIN_SPEED_KMH, true);
    assert_no_jump_log();
}

static void test_manual_change_ends_jump(void)
{
    start_base_jump();
    feed_seconds(9, HR_BPM);
    hold_belt_at(8.0f);

    feed_seconds(1, HR_BPM);
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 8.0 km/h");

    feed_seconds(69, HR_BPM);
    assert_regulator_commands_within(1, 8.1f, 8.5f);
}

static void test_belt_stop_ends_jump(void)
{
    start_base_jump();
    feed_seconds(9, HR_BPM);
    feed_standing_seconds(6, HR_BPM);
    hold_belt_at(8.0f);

    feed_seconds(70, HR_BPM);

    assert_regulator_commands_within(1, 8.1f, 8.5f);
}

// After the safety command the belt stays at 1.6 km/h, so a jump command would stand out
static void assert_no_jump_after_return_at_min_speed(void)
{
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, MIN_SPEED_KMH, true);
    hold_belt_at(MIN_SPEED_KMH);

    feed_seconds(50, HR_BPM);

    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    assert_regulator_commands_within(2, MIN_SPEED_KMH, 2.1f);
}

static void test_hr_lost_ends_jump(void)
{
    start_base_jump();
    feed_seconds(9, HR_BPM);

    feed_seconds(20, 0);

    assert_no_jump_after_return_at_min_speed();
}

static void test_hr_high_ends_jump(void)
{
    start_base_jump();
    feed_seconds(9, HR_BPM);

    feed_seconds(5, HR_ABOVE_MAX_BPM);

    assert_no_jump_after_return_at_min_speed();
}

static void test_console_limit_ends_jump(void)
{
    start_base_jump();
    feed_seconds(1, HR_BPM);
    hold_belt_at(11.5f);

    feed_seconds(1, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 11.0f, true);

    let_belt_follow_from(11.0f);
    feed_seconds(78, HR_BPM);
    assert_no_command_of(9.2f);
}

// C starts 30 s into the approach of B; its target is 10.8 + (126.5 - 127) / 5 = 10.7 km/h
static void test_next_step_replaces_jump(void)
{
    start_running_at(&THREE_STEP_PLAN, SPEED_KMH);
    feed_seconds(FIRST_STEP_S, HR_BPM);
    harness_assert_speed_command(0, 10.8f, false);

    feed_seconds(SHORT_STEP_S, HR_BPM);
    harness_assert_last_log('I', "Krok 3: skok do 10.7 km/h, źródło: oszacowanie");

    feed_seconds(40, HR_BPM);
    assert_no_command_of(9.2f);
}

static void test_unconfirmed_jump_goes_to_regulator(void)
{
    start_base_jump();
    hold_belt_at(SPEED_KMH);

    feed_seconds(29, HR_BPM);
    assert_no_warning_log();
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);

    feed_seconds(1, HR_BPM);
    harness_assert_last_log('W', UNCONFIRMED_JUMP_LOG);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 6.2f, false);

    feed_seconds(80, HR_BPM);
    assert_no_command_of(9.2f);
}

// The regulator command at T0+75 shows that the jump ended with 9.2 km/h still unconfirmed
static void test_each_command_has_own_deadline(void)
{
    start_base_jump();
    hold_belt_at(SPEED_KMH);
    feed_seconds(2, HR_BPM);
    hold_belt_at(10.8f);

    feed_seconds(57, HR_BPM);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    feed_seconds(1, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 9.2f, false);

    feed_seconds(14, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    feed_seconds(1, HR_BPM);
    TEST_ASSERT_EQUAL_INT(3, harness.speed_command_count);
    harness_assert_speed_command(2, 11.0f, false);

    feed_seconds(40, HR_BPM);
    assert_no_warning_log();
}

// The average reaches the center 143 at T0+23, so the 15 s of settling end at T0+38
static void test_new_command_restarts_deadline(void)
{
    start_base_jump();
    hold_belt_at(SPEED_KMH);
    feed_seconds(14, HR_BPM);

    feed_seconds(8, 143);
    TEST_ASSERT_EQUAL_INT(1, harness.speed_command_count);
    feed_seconds(1, 143);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 9.2f, false);

    feed_seconds(15, 143);
    assert_no_warning_log();
}

static void test_skipped_command_has_no_deadline(void)
{
    workout_plan_t plan = base_plan_with_second_range(118, 136);
    start_running_at(&plan, SPEED_KMH);
    feed_seconds(FIRST_STEP_S, HR_BPM);
    TEST_ASSERT_EQUAL_INT(0, harness.speed_command_count);

    feed_seconds(40, HR_BPM);

    assert_no_warning_log();
}

// The target of C is 6.0 + (126.5 - 127) / 5 = 5.9 km/h
static void test_old_command_waits_for_new_target(void)
{
    start_running_at(&THREE_STEP_PLAN, SPEED_KMH);
    hold_belt_at(SPEED_KMH);
    feed_seconds(FIRST_STEP_S + SHORT_STEP_S, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    harness_assert_speed_command(1, 5.9f, false);
    int log_count_at_boundary = harness.log_count;

    hold_belt_at(10.8f);
    feed_seconds(3, HR_BPM);
    TEST_ASSERT_EQUAL_INT(2, harness.speed_command_count);
    TEST_ASSERT_EQUAL_INT(log_count_at_boundary, harness.log_count);

    hold_belt_at(5.9f);
    feed_seconds(1, HR_BPM);
    hold_belt_at(10.8f);
    feed_seconds(1, HR_BPM);
    harness_assert_last_log('I', "Ręczna zmiana prędkości: 10.8 km/h");
}

static void test_jump_is_logged(void)
{
    start_base_jump();

    TEST_ASSERT_EQUAL_INT(1, harness.log_count);
    harness_assert_last_log('I', "Krok 2: skok do 9.2 km/h, źródło: pamięć");
}

// A row is written before the jump advances in its tick, so it shows the phase that ends there
static void test_trace_marks_phases(void)
{
    start_base_jump();
    feed_seconds(85, HR_BPM);
    assert_trace_phase_between(60, 120, WORKOUT_TRACE_PHASE_BOOST);
    assert_trace_phase_between(125, 135, WORKOUT_TRACE_PHASE_TARGET);
    assert_trace_phase_between(140, 145, WORKOUT_TRACE_PHASE_REGULATOR);
    assert_no_increments_between(60, 135);

    setUp();
    start_running_with_speed_max(&BASE_PLAN, 8.0f, OFF_GRID_MAX_KMH);
    feed_seconds(FIRST_STEP_S, HR_BPM);
    assert_trace_phase_between(60, 60, WORKOUT_TRACE_PHASE_BOOST);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_boost_then_target_then_regulator);
    RUN_TEST(test_target_when_average_reaches_center);
    RUN_TEST(test_direct_mode_skips_boost);
    RUN_TEST(test_estimated_rise_is_limited_and_has_no_boost);
    RUN_TEST(test_small_estimated_rise_is_not_limited);
    RUN_TEST(test_down_goes_straight);
    RUN_TEST(test_down_ends_when_average_crosses_center);
    RUN_TEST(test_lower_range_can_boost);
    RUN_TEST(test_limit_off_grid_is_never_exceeded);
    RUN_TEST(test_same_range_has_no_jump);
    RUN_TEST(test_average_at_center_starts_settling);
    RUN_TEST(test_pending_boost_forces_target_command);
    RUN_TEST(test_no_jump_without_average);
    RUN_TEST(test_no_jump_above_console_limit);
    RUN_TEST(test_no_jump_when_hr_is_lost_at_boundary);
    RUN_TEST(test_no_jump_when_belt_stands_at_boundary);
    RUN_TEST(test_no_jump_in_hr_high);
    RUN_TEST(test_manual_change_ends_jump);
    RUN_TEST(test_belt_stop_ends_jump);
    RUN_TEST(test_hr_lost_ends_jump);
    RUN_TEST(test_hr_high_ends_jump);
    RUN_TEST(test_console_limit_ends_jump);
    RUN_TEST(test_next_step_replaces_jump);
    RUN_TEST(test_unconfirmed_jump_goes_to_regulator);
    RUN_TEST(test_each_command_has_own_deadline);
    RUN_TEST(test_new_command_restarts_deadline);
    RUN_TEST(test_skipped_command_has_no_deadline);
    RUN_TEST(test_old_command_waits_for_new_target);
    RUN_TEST(test_jump_is_logged);
    RUN_TEST(test_trace_marks_phases);
    return UNITY_END();
}
