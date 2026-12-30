#include <string.h>
#include <unity.h>
#include "hr_speed_memory.h"
#include "workout.h"
#include "workout_harness.h"

#define FAST_KMH 9.5f
#define FAST_BPM 142
#define SLOW_KMH 6.4f
#define SLOW_BPM 120
#define HR_ABOVE_MAX_BPM 180
#define NO_HR 0
#define LONG_STEP_S 180
#define SHORT_STEP_S 60
#define CUT_STEP_S 300
#define MIN_KMH 1.6f
#define PREVIOUS_STEP_SOURCE "poprzednie powtórzenie"
#define STEP_C_ESTIMATE_LOG "Krok 3: skok do 7.4 km/h, źródło: oszacowanie"

#define STEP_A { .hr_low = 138, .hr_high = 148, .duration_s = LONG_STEP_S }
#define STEP_B { .hr_low = 115, .hr_high = 138, .duration_s = SHORT_STEP_S }
#define STEP_C { .hr_low = 138, .hr_high = 148, .duration_s = SHORT_STEP_S }

// A leaves the point 142 bpm at 9.5 km/h, so C with the middle at 143 bpm targets 9.7 km/h.
// Estimated from B alone, 120 bpm at 6.4 km/h, C targets 7.4 km/h: an
// estimate rises by at most 1 km/h.
static const workout_plan_t BASE_PLAN = {
    .steps = { STEP_A, STEP_B, STEP_C }, .step_count = 3, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t TWO_REPETITIONS_PLAN = {
    .steps = { STEP_A, STEP_B, STEP_A, STEP_B, STEP_C }, .step_count = 5, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t MEASURED_LAST_STEP_PLAN = {
    .steps = { STEP_A, STEP_B, STEP_A }, .step_count = 3, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t PLAN_WITHOUT_C = {
    .steps = { STEP_A, STEP_B }, .step_count = 2, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t PLAN_WITHOUT_A = {
    .steps = { STEP_B, STEP_C }, .step_count = 2, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t PLAN_A = {
    .steps = { STEP_A }, .step_count = 1, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t PLAN_B = {
    .steps = { STEP_B }, .step_count = 1, .jump = WORKOUT_JUMP_DIRECT,
};

// B is long enough to end the workout inside it
static const workout_plan_t PLAN_A_LONG_B = {
    .steps = { STEP_A, { .hr_low = 115, .hr_high = 138, .duration_s = 300 } },
    .step_count = 2, .jump = WORKOUT_JUMP_DIRECT,
};

// Its last minute starts at the 240th second
static const workout_plan_t CUT_STEP_PLAN = {
    .steps = { { .hr_low = 138, .hr_high = 148, .duration_s = CUT_STEP_S } },
    .step_count = 1, .jump = WORKOUT_JUMP_DIRECT,
};

void setUp(void)
{
    harness_reset();
}

void tearDown(void) {}

// The belt keeps the given speed whatever the workout commands
static void feed_seconds(int seconds, float speed_kmh, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) harness_feed_moving(speed_kmh, hr_bpm);
}

static void feed_standing_seconds(int seconds, uint8_t hr_bpm)
{
    for (int second = 0; second < seconds; second++) harness_feed_standing(0.0f, hr_bpm);
}

static void feed_step_a(void)
{
    feed_seconds(LONG_STEP_S, FAST_KMH, FAST_BPM);
}

// Ends with the boundary tick of the next step
static void feed_step_b(void)
{
    feed_seconds(SHORT_STEP_S, SLOW_KMH, SLOW_BPM);
}

static void assert_last_speed_command(float speed_kmh)
{
    TEST_ASSERT_GREATER_THAN_INT(0, harness.speed_command_count);
    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.speed_command_count);
    harness_assert_speed_command(harness.speed_command_count - 1, speed_kmh, false);
}

static void assert_step_c_is_estimated(void)
{
    harness_assert_last_log('I', STEP_C_ESTIMATE_LOG);
    assert_last_speed_command(7.4f);
}

static hr_speed_memory_t take_saved_memory(void)
{
    hr_speed_memory_t memory = { 0 };
    TEST_ASSERT_TRUE(workout_take_unsaved_memory(&harness.workout, &memory));
    return memory;
}

static void assert_nearest_point(const hr_speed_memory_t *memory, float center_bpm, float hr_bpm, float speed_kmh)
{
    speed_point_t point = { 0 };
    TEST_ASSERT_TRUE(hr_speed_memory_find(memory, center_bpm, &point));
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, hr_bpm, point.hr_bpm);
    TEST_ASSERT_FLOAT_WITHIN(HARNESS_FLOAT_TOLERANCE, speed_kmh, point.speed_kmh);
}

static void test_repeated_range_uses_previous_step(void)
{
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_step_a();
    feed_step_b();

    harness_assert_last_log('I', "Krok 3: skok do 9.7 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(9.7f);
}

static void test_boost_starts_from_current_speed(void)
{
    workout_plan_t plan = BASE_PLAN;
    plan.jump = WORKOUT_JUMP_BOOST;
    harness_start_running(&plan, FAST_KMH);
    feed_step_a();
    feed_seconds(SHORT_STEP_S, 7.5f, SLOW_BPM);

    harness_assert_last_log('I', "Krok 3: skok do 9.7 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(10.8f);
}

static void test_only_last_minute_counts(void)
{
    harness_start_running(&BASE_PLAN, 9.2f);
    feed_seconds(119, 9.2f, 139);
    feed_seconds(61, FAST_KMH, FAST_BPM);
    feed_step_b();

    harness_assert_last_log('I', "Krok 3: skok do 9.7 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(9.7f);
}

static void test_latest_repetition_wins(void)
{
    harness_start_running(&TWO_REPETITIONS_PLAN, FAST_KMH);
    feed_step_a();
    feed_step_b();
    feed_seconds(LONG_STEP_S, 10.0f, FAST_BPM);
    feed_step_b();

    harness_assert_last_log('I', "Krok 5: skok do 10.2 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(10.2f);
}

static void test_average_on_range_edge_counts(void)
{
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(LONG_STEP_S, FAST_KMH, 138);
    feed_step_b();

    harness_assert_last_log('I', "Krok 3: skok do 10.5 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(10.5f);
}

// Each interruption leaves the averages of the last minute in the range,
// so only the interruption itself can take the point away
static void test_step_leaves_no_point(void)
{
    // A one second too short
    workout_plan_t plan = BASE_PLAN;
    plan.steps[0].duration_s = 179;
    harness_start_running(&plan, FAST_KMH);
    feed_seconds(179, FAST_KMH, FAST_BPM);
    feed_step_b();
    assert_step_c_is_estimated();

    // Average below the range
    setUp();
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(LONG_STEP_S, FAST_KMH, 137);
    feed_step_b();
    assert_step_c_is_estimated();

    // hr_lost in the last minute
    setUp();
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(125, FAST_KMH, FAST_BPM);
    feed_seconds(15, FAST_KMH, NO_HR);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    feed_seconds(40, FAST_KMH, FAST_BPM);
    feed_step_b();
    assert_step_c_is_estimated();

    // hr_high in the last minute
    setUp();
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(130, FAST_KMH, FAST_BPM);
    feed_seconds(3, FAST_KMH, HR_ABOVE_MAX_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_HIGH, harness_status().state);
    feed_seconds(47, FAST_KMH, FAST_BPM);
    feed_step_b();
    assert_step_c_is_estimated();

    // Standing belt in the last minute
    setUp();
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(130, FAST_KMH, FAST_BPM);
    feed_standing_seconds(3, FAST_BPM);
    feed_seconds(47, FAST_KMH, FAST_BPM);
    feed_step_b();
    assert_step_c_is_estimated();
}

// The state is still running before the boundary tick, so only that tick can take the point away
static void test_hr_lost_on_boundary_tick_leaves_no_point(void)
{
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(165, FAST_KMH, FAST_BPM);
    feed_seconds(14, FAST_KMH, NO_HR);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);
    feed_seconds(1, FAST_KMH, NO_HR);
    TEST_ASSERT_EQUAL_INT(WORKOUT_HR_LOST, harness_status().state);
    feed_step_b();

    assert_step_c_is_estimated();
}

static void test_interruption_before_last_minute_is_ignored(void)
{
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_seconds(99, FAST_KMH, FAST_BPM);
    feed_standing_seconds(3, FAST_BPM);
    feed_seconds(78, FAST_KMH, FAST_BPM);
    feed_step_b();

    harness_assert_last_log('I', "Krok 3: skok do 9.7 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(9.7f);
}

static void test_other_range_is_not_used(void)
{
    workout_plan_t plan = BASE_PLAN;
    plan.steps[2].hr_low = 139;
    harness_start_running(&plan, FAST_KMH);
    feed_step_a();
    feed_step_b();

    assert_step_c_is_estimated();
}

static void test_points_do_not_survive_restart(void)
{
    harness_start_running(&PLAN_WITHOUT_C, FAST_KMH);
    feed_step_a();
    feed_step_b();
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    workout_stop(&harness.workout);

    harness_start_running(&PLAN_WITHOUT_A, SLOW_KMH);
    feed_step_b();

    TEST_ASSERT_LESS_OR_EQUAL_INT(HARNESS_MAX_RECORDED, harness.log_count);
    const char *last_log = harness.log_texts[harness.log_count - 1];
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(last_log, "Krok 2: skok do"), last_log);
    TEST_ASSERT_NULL_MESSAGE(strstr(last_log, PREVIOUS_STEP_SOURCE), last_log);
}

static void test_finished_workout_keeps_last_step_point(void)
{
    harness_start_running(&MEASURED_LAST_STEP_PLAN, 9.2f);
    feed_seconds(LONG_STEP_S, 9.2f, 139);
    feed_step_b();
    feed_step_a();

    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    hr_speed_memory_t memory = take_saved_memory();
    assert_nearest_point(&memory, 139.0f, 139.0f, 9.2f);
    assert_nearest_point(&memory, 142.0f, 142.0f, 9.5f);
}

static void test_workout_stopped_mid_step_leaves_no_point_of_that_step(void)
{
    harness_start_running(&MEASURED_LAST_STEP_PLAN, 9.2f);
    feed_seconds(LONG_STEP_S, 9.2f, 139);
    feed_step_b();
    feed_seconds(150, FAST_KMH, FAST_BPM);
    workout_stop(&harness.workout);

    hr_speed_memory_t memory = take_saved_memory();
    assert_nearest_point(&memory, 142.0f, 139.0f, 9.2f);
}

// Both repetitions fall into the same 5 bpm slot of the memory, which keeps the last point it gets
static void test_later_step_replaces_point_in_memory(void)
{
    harness_start_running(&MEASURED_LAST_STEP_PLAN, 9.2f);
    feed_seconds(LONG_STEP_S, 9.2f, 141);
    feed_step_b();
    feed_step_a();

    hr_speed_memory_t memory = take_saved_memory();
    assert_nearest_point(&memory, 141.0f, 142.0f, 9.5f);
}

static void load_memory_point(float hr_bpm, float speed_kmh)
{
    hr_speed_memory_t memory = { 0 };
    hr_speed_memory_put(&memory, (speed_point_t){ .hr_bpm = hr_bpm, .speed_kmh = speed_kmh });
    workout_load_memory(&harness.workout, &memory);
}

static void run_workout_a_to_end(void)
{
    harness_start_running(&PLAN_A, FAST_KMH);
    feed_step_a();
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
}

// Leaves the workout in step B, 10 s after the point of A
static void run_step_a_into_long_b(void)
{
    harness_start_running(&PLAN_A_LONG_B, FAST_KMH);
    feed_step_a();
    feed_seconds(10, SLOW_KMH, SLOW_BPM);
}

// Stop comes 60 s after the belt slowed to the minimum with the heart rate above the maximum
static void feed_until_hr_protection_stops(void)
{
    feed_seconds(61, MIN_KMH, HR_ABOVE_MAX_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_STOPPED, harness_status().state);
}

static void assert_memory_of_step_a_is_taken_once(void)
{
    hr_speed_memory_t memory = take_saved_memory();
    assert_nearest_point(&memory, 143.0f, 142.0f, FAST_KMH);

    TEST_ASSERT_FALSE(workout_take_unsaved_memory(&harness.workout, &memory));
}

static void assert_nothing_to_save(void)
{
    hr_speed_memory_t memory = { 0 };
    TEST_ASSERT_FALSE(workout_take_unsaved_memory(&harness.workout, &memory));
}

// B and C alone: a point of an earlier workout can come only from the memory
static void run_next_workout_to_step_c(void)
{
    workout_stop(&harness.workout);
    harness_start_running(&PLAN_WITHOUT_A, SLOW_KMH);
    feed_step_b();
}

static void assert_cut_step_saved_nothing(void)
{
    assert_nothing_to_save();
    run_next_workout_to_step_c();
    harness_assert_last_log('I', "Krok 2: skok do 7.4 km/h, źródło: oszacowanie");
    assert_last_speed_command(7.4f);
}

static void test_next_workout_uses_memory(void)
{
    run_workout_a_to_end();

    run_next_workout_to_step_c();

    harness_assert_last_log('I', "Krok 2: skok do 9.7 km/h, źródło: pamięć");
    assert_last_speed_command(9.7f);
}

static void test_previous_step_beats_memory(void)
{
    load_memory_point(143.0f, 8.0f);
    harness_start_running(&BASE_PLAN, FAST_KMH);
    feed_step_a();
    feed_step_b();

    harness_assert_last_log('I', "Krok 3: skok do 9.7 km/h, źródło: poprzednie powtórzenie");
    assert_last_speed_command(9.7f);
}

// A leaves a point in the slot of the loaded one, but only the end of the workout adds it
static void test_memory_is_fixed_during_workout(void)
{
    workout_plan_t plan = BASE_PLAN;
    plan.steps[2].hr_low = 139;
    load_memory_point(142.0f, 8.0f);
    harness_start_running(&plan, FAST_KMH);
    feed_step_a();
    feed_step_b();

    harness_assert_last_log('I', "Krok 3: skok do 8.3 km/h, źródło: pamięć");
    assert_last_speed_command(8.3f);
}

static void test_memory_is_taken_once(void)
{
    run_workout_a_to_end();
    assert_memory_of_step_a_is_taken_once();

    // The user ends the workout
    setUp();
    run_step_a_into_long_b();
    workout_stop(&harness.workout);
    assert_memory_of_step_a_is_taken_once();

    // Stop of the heart rate protection
    setUp();
    run_step_a_into_long_b();
    feed_until_hr_protection_stops();
    assert_memory_of_step_a_is_taken_once();

    // Treadmill lost
    setUp();
    run_step_a_into_long_b();
    workout_on_disconnect(&harness.workout);
    assert_memory_of_step_a_is_taken_once();
}

static void test_workout_without_point_saves_nothing(void)
{
    harness_start_running(&PLAN_B, SLOW_KMH);
    feed_step_b();
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);

    assert_nothing_to_save();
}

// Every end falls between the 245th and the 295th second, inside the measured minute
static void test_cut_step_saves_nothing(void)
{
    // The user ends the workout
    harness_start_running(&CUT_STEP_PLAN, FAST_KMH);
    feed_seconds(250, FAST_KMH, FAST_BPM);
    workout_stop(&harness.workout);
    assert_cut_step_saved_nothing();

    // Treadmill lost
    setUp();
    harness_start_running(&CUT_STEP_PLAN, FAST_KMH);
    feed_seconds(250, FAST_KMH, FAST_BPM);
    workout_on_disconnect(&harness.workout);
    assert_cut_step_saved_nothing();

    // The belt stands for 10 s
    setUp();
    harness_start_running(&CUT_STEP_PLAN, FAST_KMH);
    feed_seconds(250, FAST_KMH, FAST_BPM);
    feed_standing_seconds(11, FAST_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    assert_cut_step_saved_nothing();

    // Stop of the heart rate protection
    setUp();
    harness_start_running(&CUT_STEP_PLAN, FAST_KMH);
    feed_seconds(200, FAST_KMH, FAST_BPM);
    feed_until_hr_protection_stops();
    assert_cut_step_saved_nothing();
}

static void test_unsaved_memory_survives_new_start(void)
{
    run_workout_a_to_end();
    workout_stop(&harness.workout);
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, harness_start_workout(&PLAN_B));

    assert_memory_of_step_a_is_taken_once();
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_repeated_range_uses_previous_step);
    RUN_TEST(test_boost_starts_from_current_speed);
    RUN_TEST(test_only_last_minute_counts);
    RUN_TEST(test_latest_repetition_wins);
    RUN_TEST(test_average_on_range_edge_counts);
    RUN_TEST(test_step_leaves_no_point);
    RUN_TEST(test_hr_lost_on_boundary_tick_leaves_no_point);
    RUN_TEST(test_interruption_before_last_minute_is_ignored);
    RUN_TEST(test_other_range_is_not_used);
    RUN_TEST(test_points_do_not_survive_restart);
    RUN_TEST(test_finished_workout_keeps_last_step_point);
    RUN_TEST(test_workout_stopped_mid_step_leaves_no_point_of_that_step);
    RUN_TEST(test_later_step_replaces_point_in_memory);
    RUN_TEST(test_next_workout_uses_memory);
    RUN_TEST(test_previous_step_beats_memory);
    RUN_TEST(test_memory_is_fixed_during_workout);
    RUN_TEST(test_memory_is_taken_once);
    RUN_TEST(test_workout_without_point_saves_nothing);
    RUN_TEST(test_cut_step_saves_nothing);
    RUN_TEST(test_unsaved_memory_survives_new_start);
    return UNITY_END();
}
