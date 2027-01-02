// Usual speed of each step of a started plan: where it comes from in the speed memory, its limits and rounding,
// and how long it stays the same.
// setUp starts every test with a new workout, nothing else to clean up.
// Run: pio test -e native -f test_workout_usual_speed
#include <unity.h>
#include "hr_speed_memory.h"
#include "workout.h"
#include "workout_harness.h"

#define RUN_KMH 9.5f
#define RUN_BPM 142
#define MEASURED_STEP_S 180

void setUp(void)
{
    harness_reset();
}

void tearDown(void) {}

static void start(const workout_plan_t *plan)
{
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, harness_start_workout(plan));
}

static void assert_usual_speed(int step_index, float expected_kmh, const char *message)
{
    workout_started_plan_t started = { 0 };
    workout_copy_started_plan(&harness.workout, &started);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(HARNESS_FLOAT_TOLERANCE, expected_kmh, started.usual_speeds_kmh[step_index],
                                     message);
}

static void test_usual_speed_comes_from_memory(void)
{
    static const workout_plan_t plan = {
        .steps = {
            { .hr_low = 138, .hr_high = 148, .duration_s = 480 },
            { .hr_low = 115, .hr_high = 138, .duration_s = 180 },
        },
        .step_count = 2,
    };
    harness_load_memory_point((speed_point_t){ .hr_bpm = 140.0f, .speed_kmh = 9.0f });

    start(&plan);

    assert_usual_speed(0, 9.6f, "138-148");
    assert_usual_speed(1, 0.0f, "115-138, its middle is 13.5 bpm from the point");
}

// The middle of the range is 143 bpm
static void test_point_further_than_10_bpm_is_not_used(void)
{
    const workout_plan_t plan = harness_one_step_plan(138, 148, 480);

    harness_load_memory_point((speed_point_t){ .hr_bpm = 153.0f, .speed_kmh = 9.0f });
    start(&plan);
    assert_usual_speed(0, 7.0f, "point 10 bpm away");

    harness_reset();
    harness_load_memory_point((speed_point_t){ .hr_bpm = 154.0f, .speed_kmh = 9.0f });
    start(&plan);
    assert_usual_speed(0, 0.0f, "point 11 bpm away");

    harness_reset();
    start(&plan);
    assert_usual_speed(0, 0.0f, "empty memory");
}

static void test_usual_speed_stays_within_limits(void)
{
    const workout_plan_t plan = harness_one_step_plan(138, 148, 480);

    harness_load_memory_point((speed_point_t){ .hr_bpm = 143.0f, .speed_kmh = 12.0f });
    start(&plan);
    assert_usual_speed(0, 11.0f, "above the maximum");

    harness_reset();
    harness_load_memory_point((speed_point_t){ .hr_bpm = 143.0f, .speed_kmh = 1.0f });
    start(&plan);
    assert_usual_speed(0, 1.6f, "below the minimum");
}

// 9.56 km/h at 142.5 bpm; the middle cut to 142 bpm would give 9.46 km/h
static void test_center_of_range_keeps_its_half(void)
{
    const workout_plan_t plan = harness_one_step_plan(138, 147, 480);
    harness_load_memory_point((speed_point_t){ .hr_bpm = 140.0f, .speed_kmh = 9.06f });

    start(&plan);

    assert_usual_speed(0, 9.6f, "138-147");
}

// The further point would give 8.6 km/h
static void test_nearest_point_is_used(void)
{
    const workout_plan_t plan = harness_one_step_plan(138, 148, 480);
    hr_speed_memory_t memory = { 0 };
    hr_speed_memory_put(&memory, (speed_point_t){ .hr_bpm = 135.0f, .speed_kmh = 7.0f });
    hr_speed_memory_put(&memory, (speed_point_t){ .hr_bpm = 145.0f, .speed_kmh = 10.0f });
    workout_load_memory(&harness.workout, &memory);

    start(&plan);

    assert_usual_speed(0, 9.6f, "138-148");
}

// The first workout leaves the point 142 bpm at 9.5 km/h in the memory
static void test_next_start_uses_new_memory(void)
{
    const workout_plan_t plan = harness_one_step_plan(138, 148, MEASURED_STEP_S);
    harness_load_memory_point((speed_point_t){ .hr_bpm = 140.0f, .speed_kmh = 9.0f });
    harness_start_running(&plan, RUN_KMH);
    for (int second = 0; second < MEASURED_STEP_S; second++) harness_feed_moving(RUN_KMH, RUN_BPM);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);
    assert_usual_speed(0, 9.6f, "after the end of the first workout");

    workout_stop(&harness.workout);
    start(&plan);

    assert_usual_speed(0, 9.7f, "after the next start");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_usual_speed_comes_from_memory);
    RUN_TEST(test_point_further_than_10_bpm_is_not_used);
    RUN_TEST(test_usual_speed_stays_within_limits);
    RUN_TEST(test_center_of_range_keeps_its_half);
    RUN_TEST(test_nearest_point_is_used);
    RUN_TEST(test_next_start_uses_new_memory);
    return UNITY_END();
}
