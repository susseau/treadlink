#include <string.h>
#include <unity.h>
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
#define PREVIOUS_STEP_SOURCE "poprzednie powtórzenie"
#define STEP_C_ESTIMATE_LOG "Krok 3: skok do 11.0 km/h, źródło: oszacowanie"

#define STEP_A { .hr_low = 138, .hr_high = 148, .duration_s = LONG_STEP_S }
#define STEP_B { .hr_low = 115, .hr_high = 138, .duration_s = SHORT_STEP_S }
#define STEP_C { .hr_low = 138, .hr_high = 148, .duration_s = SHORT_STEP_S }

// A leaves the point 142 bpm at 9.5 km/h, so C with the middle at 143 bpm targets 9.7 km/h.
// Estimated from B alone, 120 bpm at 6.4 km/h, C targets 11.0 km/h.
static const workout_plan_t BASE_PLAN = {
    .steps = { STEP_A, STEP_B, STEP_C }, .step_count = 3, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t TWO_REPETITIONS_PLAN = {
    .steps = { STEP_A, STEP_B, STEP_A, STEP_B, STEP_C }, .step_count = 5, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t PLAN_WITHOUT_C = {
    .steps = { STEP_A, STEP_B }, .step_count = 2, .jump = WORKOUT_JUMP_DIRECT,
};

static const workout_plan_t PLAN_WITHOUT_A = {
    .steps = { STEP_B, STEP_C }, .step_count = 2, .jump = WORKOUT_JUMP_DIRECT,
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
    assert_last_speed_command(11.0f);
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_repeated_range_uses_previous_step);
    RUN_TEST(test_boost_starts_from_current_speed);
    RUN_TEST(test_only_last_minute_counts);
    RUN_TEST(test_latest_repetition_wins);
    RUN_TEST(test_average_on_range_edge_counts);
    RUN_TEST(test_step_leaves_no_point);
    RUN_TEST(test_interruption_before_last_minute_is_ignored);
    RUN_TEST(test_other_range_is_not_used);
    RUN_TEST(test_points_do_not_survive_restart);
    return UNITY_END();
}
