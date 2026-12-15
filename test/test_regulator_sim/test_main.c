#include <unity.h>
#include "hr_regulator.h"
#include "runner_sim.h"
#include "step_regulator.h"

#define SIM_STEP_MS 1000
#define FLOOR_KMH 1.6f
#define MAX_KMH 11.0f
#define START_KMH 1.6f
#define START_HR_BPM 83.0f
#define FLOAT_TOLERANCE 0.001f
#define SETTLED_STREAK_S 30

typedef struct {
    void *regulator;
    void (*add_sample)(void *regulator, uint8_t hr_bpm, uint32_t now_ms);
    bool (*step)(void *regulator, uint32_t now_ms, float current_kmh, float *target_kmh);
} controller_t;

typedef struct {
    uint8_t hr_low;
    uint8_t hr_high;
    bool entered_range;
    uint32_t first_entry_s;
    uint32_t outside_streak_s;
    uint32_t longest_outside_after_entry_s;
    uint32_t inside_streak_s;
    bool settled;
    uint32_t settled_since_s;
    float highest_speed_kmh;
} range_tracker_t;

void setUp(void) {}
void tearDown(void) {}

static runner_sim_params_t sim_params(uint32_t seed, uint32_t treadmill_delay_ms)
{
    return (runner_sim_params_t){
        .hr_rest_bpm = 70.0f,
        .hr_per_kmh = 8.0f,
        .tau_s = 45.0f,
        .noise_bpm = 2.0f,
        .treadmill_delay_ms = treadmill_delay_ms,
        .seed = seed,
    };
}

static void new_add_sample(void *regulator, uint8_t hr_bpm, uint32_t now_ms)
{
    hr_reg_add_sample(regulator, hr_bpm, now_ms);
}

static bool new_step(void *regulator, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    hr_reg_input_t input = {
        .now_ms = now_ms, .current_kmh = current_kmh, .floor_kmh = FLOOR_KMH, .max_kmh = MAX_KMH,
    };
    return hr_reg_step(regulator, &input, target_kmh);
}

static void baseline_add_sample(void *regulator, uint8_t hr_bpm, uint32_t now_ms)
{
    step_reg_add_sample(regulator, hr_bpm, now_ms);
}

static bool baseline_step(void *regulator, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    return step_reg_step(regulator, now_ms, current_kmh, target_kmh);
}

static void note_speed(range_tracker_t *tracker, float speed_kmh)
{
    if (speed_kmh > tracker->highest_speed_kmh) {
        tracker->highest_speed_kmh = speed_kmh;
    }
}

static void note_inside(range_tracker_t *tracker, uint32_t now_s)
{
    if (!tracker->entered_range) {
        tracker->entered_range = true;
        tracker->first_entry_s = now_s;
    }
    tracker->outside_streak_s = 0;
    tracker->inside_streak_s++;
    if (!tracker->settled && tracker->inside_streak_s >= SETTLED_STREAK_S) {
        tracker->settled = true;
        tracker->settled_since_s = now_s - SETTLED_STREAK_S;
    }
}

static void note_outside(range_tracker_t *tracker)
{
    tracker->inside_streak_s = 0;
    tracker->outside_streak_s++;
    if (tracker->entered_range && tracker->outside_streak_s > tracker->longest_outside_after_entry_s) {
        tracker->longest_outside_after_entry_s = tracker->outside_streak_s;
    }
}

static void note_hr(range_tracker_t *tracker, uint8_t hr_bpm, uint32_t now_s)
{
    if (hr_bpm >= tracker->hr_low && hr_bpm <= tracker->hr_high) {
        note_inside(tracker, now_s);
    } else {
        note_outside(tracker);
    }
}

// Runs the closed loop for (from_s, to_s] and returns what the heart rate did against the range
static range_tracker_t run_loop(runner_sim_t *sim, controller_t controller, range_tracker_t tracker,
                                uint32_t from_s, uint32_t to_s)
{
    for (uint32_t now_s = from_s + 1; now_s <= to_s; now_s++) {
        uint32_t now_ms = now_s * SIM_STEP_MS;
        runner_sim_advance(sim, now_ms);
        uint8_t hr_bpm = runner_sim_hr_bpm(sim);
        note_hr(&tracker, hr_bpm, now_s);
        note_speed(&tracker, runner_sim_speed_kmh(sim));

        controller.add_sample(controller.regulator, hr_bpm, now_ms);
        float target_kmh;
        if (controller.step(controller.regulator, now_ms, runner_sim_speed_kmh(sim), &target_kmh)) {
            note_speed(&tracker, target_kmh);
            runner_sim_command(sim, target_kmh, now_ms);
        }
    }
    return tracker;
}

static void assert_ka7(uint32_t seed, uint32_t treadmill_delay_ms)
{
    runner_sim_params_t params = sim_params(seed, treadmill_delay_ms);
    runner_sim_t sim;
    runner_sim_init(&sim, &params, START_KMH, START_HR_BPM);
    hr_reg_t regulator;
    hr_reg_init(&regulator, &HR_REG_DEFAULT_PARAMS, 117, 137);
    controller_t controller = { &regulator, new_add_sample, new_step };
    range_tracker_t tracker = { .hr_low = 117, .hr_high = 137 };

    tracker = run_loop(&sim, controller, tracker, 0, 600);

    TEST_ASSERT_TRUE(tracker.entered_range);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(240, tracker.first_entry_s);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(30, tracker.longest_outside_after_entry_s);
    TEST_ASSERT_TRUE(tracker.highest_speed_kmh <= MAX_KMH + FLOAT_TOLERANCE);
}

// Seconds from the range change to the start of the first 30 s in a row inside the new range
static uint32_t settle_time_after_range_change(controller_t controller,
                                               void (*set_range)(void *regulator, uint8_t hr_low, uint8_t hr_high))
{
    runner_sim_params_t params = sim_params(1, 3000);
    runner_sim_t sim;
    runner_sim_init(&sim, &params, START_KMH, START_HR_BPM);
    range_tracker_t before_change = { .hr_low = 138, .hr_high = 148 };
    run_loop(&sim, controller, before_change, 0, 600);

    set_range(controller.regulator, 115, 138);
    range_tracker_t after_change = { .hr_low = 115, .hr_high = 138 };
    after_change = run_loop(&sim, controller, after_change, 600, 1200);

    return after_change.settled ? after_change.settled_since_s - 600 : 600;
}

static void new_set_range(void *regulator, uint8_t hr_low, uint8_t hr_high)
{
    hr_reg_set_range(regulator, hr_low, hr_high);
}

static void baseline_set_range(void *regulator, uint8_t hr_low, uint8_t hr_high)
{
    step_reg_set_range(regulator, hr_low, hr_high);
}

void test_ka7_reaches_range_in_4_min_and_stays(void)
{
    assert_ka7(1, 3000);
}

void test_ka8_new_regulator_beats_step_regulator(void)
{
    hr_reg_t new_regulator;
    hr_reg_init(&new_regulator, &HR_REG_DEFAULT_PARAMS, 138, 148);
    controller_t new_controller = { &new_regulator, new_add_sample, new_step };
    step_reg_t baseline_regulator;
    step_reg_init(&baseline_regulator, 138, 148);
    controller_t baseline_controller = { &baseline_regulator, baseline_add_sample, baseline_step };

    uint32_t new_settle_s = settle_time_after_range_change(new_controller, new_set_range);
    uint32_t baseline_settle_s = settle_time_after_range_change(baseline_controller, baseline_set_range);

    TEST_ASSERT_LESS_THAN_UINT32(baseline_settle_s, new_settle_s);
}

void test_ka7_holds_with_other_seeds(void)
{
    assert_ka7(2, 3000);
    assert_ka7(3, 3000);
}

void test_ka7_holds_with_5s_treadmill_delay(void)
{
    assert_ka7(1, 5000);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ka7_reaches_range_in_4_min_and_stays);
    RUN_TEST(test_ka8_new_regulator_beats_step_regulator);
    RUN_TEST(test_ka7_holds_with_other_seeds);
    RUN_TEST(test_ka7_holds_with_5s_treadmill_delay);
    return UNITY_END();
}
