// Whole multi-step workout on the simulated runner; every trial builds its own simulation, nothing to clean up.
// Run: pio test -e native -f test_workout_sim
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "run_metrics.h"
#include "runner_sim.h"
#include "workout.h"
#include "workout_plan_json.h"
#include "workout_sim.h"

#define START_KMH 6.0f
#define START_HR_BPM 90.0f
#define SEED_COUNT 20
#define FIRST_FAST_STEP 2
// Nothing is remembered yet, so the speed rises by 1 km/h and the regulator adds the rest
#define FIRST_FAST_ENTRY_LIMIT_S 200
#define HIGHEST_ALLOWED_HR_BPM 150  // 148 of the fast range and 2 of sensor noise
#define STEP_COUNT 7
#define RUN_END_S 2460  // the 40 min workout with a margin for the belt start

// The example of README.md
#define WORKOUT_JSON \
    "{\"jump\":\"boost\",\"steps\":[" \
    "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":420}," \
    "{\"repeat\":3,\"steps\":[" \
    "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480}," \
    "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":180}]}]}"

typedef struct {
    float speed_max_kmh;
    uint32_t fast_entry_limit_s;  // to 138-148, from the second fast step on
    uint32_t easy_entry_limit_s;  // to 115-138
} speed_limit_case_t;

typedef struct {
    uint32_t started_at_s;
    run_metrics_t metrics;
} step_run_t;

typedef struct {
    workout_sim_t sim;
    workout_status_t status;            // after the last second
    uint8_t step;                       // 1-based, as in the status
    step_run_t step_runs[STEP_COUNT];
} trial_t;

static const speed_limit_case_t SPEED_LIMIT_CASES[] = { { 11.0f, 75, 60 }, { 10.0f, 100, 60 } };

void setUp(void) {}
void tearDown(void) {}

// Heart rate line of a runner: 5 bpm per km/h is the fit to the runs of December 2026 before
// the multi-step workouts, the run of 2026-12-29 showed about twice as much
typedef struct { float hr_rest_bpm, hr_per_kmh; } heart_line_t;
static const heart_line_t USUAL_HEART = { 96.0f, 5.0f };
static const heart_line_t STRONG_HEART = { 53.5f, 11.0f };

static runner_sim_params_t runner_params(heart_line_t heart, uint32_t seed)
{
    return (runner_sim_params_t){
        .hr_rest_bpm = heart.hr_rest_bpm,
        .hr_per_kmh = heart.hr_per_kmh,
        .tau_rise_s = 65.0f,
        .tau_fall_s = 35.0f,
        .noise_bpm = 2.0f,
        .hr_refresh_ms = 5000,
        .treadmill_delay_ms = 3000,
        .seed = seed,
    };
}

// The even steps of the workout are the fast ones
static bool is_fast_step(uint8_t step)
{
    return step % 2 == 0;
}

static void begin_step_run(trial_t *trial, uint8_t step)
{
    run_metrics_range_t range = is_fast_step(step) ? (run_metrics_range_t){ 138, 148, 0 }
                                                   : (run_metrics_range_t){ 115, 138, 0 };
    trial->step = step;
    step_run_t *step_run = &trial->step_runs[step - 1];
    step_run->started_at_s = trial->sim.now_s;
    run_metrics_init(&step_run->metrics, range);
    workout_sim_measure(&trial->sim, &step_run->metrics);
}

static void start_trial(trial_t *trial, float speed_max_kmh, runner_sim_params_t params)
{
    memset(trial, 0, sizeof(*trial));
    workout_sim_runner_t runner = {
        .params = params, .speed_kmh = START_KMH, .hr_bpm = START_HR_BPM,
    };
    workout_sim_init(&trial->sim, &runner);

    workout_plan_t plan;
    TEST_ASSERT_TRUE(workout_plan_json_parse(WORKOUT_JSON, strlen(WORKOUT_JSON), &plan));
    workout_limits_t limits = { .speed_max_kmh = speed_max_kmh, .speed_min_kmh = 1.6f, .hr_max_bpm = 180 };
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_sim_start(&trial->sim, &plan, &limits));
    begin_step_run(trial, 1);
}

static void run_trial(trial_t *trial)
{
    while (trial->sim.now_s < RUN_END_S) {
        trial->status = workout_sim_run_second(&trial->sim);
        if (trial->status.state == WORKOUT_FINISHED) return;
        if (trial->status.step > trial->step) begin_step_run(trial, trial->status.step);
    }
}

static void assert_all_steps_finished(const trial_t *trial, const char *trial_name)
{
    TEST_ASSERT_EQUAL_INT_MESSAGE(WORKOUT_FINISHED, trial->status.state, trial_name);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(STEP_COUNT, trial->step, trial_name);
    for (uint8_t step = 2; step <= STEP_COUNT; step++) {
        TEST_ASSERT_GREATER_THAN_UINT32_MESSAGE(0, trial->step_runs[step - 1].started_at_s, trial_name);
    }
}

static void assert_step_entered_in_time(const trial_t *trial, uint8_t step, uint32_t entry_limit_s,
                                        const char *trial_name)
{
    const step_run_t *step_run = &trial->step_runs[step - 1];
    char step_name[64];
    snprintf(step_name, sizeof(step_name), "%s step %u", trial_name, (unsigned)step);

    TEST_ASSERT_TRUE_MESSAGE(step_run->metrics.settled, step_name);
    uint32_t entry_time_s = step_run->metrics.settled_since_s - step_run->started_at_s;
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(entry_limit_s, entry_time_s, step_name);
}

static uint32_t entry_limit_s(const speed_limit_case_t *limit_case, uint8_t step)
{
    if (step == FIRST_FAST_STEP) return FIRST_FAST_ENTRY_LIMIT_S;
    return is_fast_step(step) ? limit_case->fast_entry_limit_s : limit_case->easy_entry_limit_s;
}

static void assert_trial(const speed_limit_case_t *limit_case, uint32_t seed)
{
    char trial_name[40];
    snprintf(trial_name, sizeof(trial_name), "limit %.1f seed %u",
             (double)limit_case->speed_max_kmh, (unsigned)seed);
    trial_t trial;
    start_trial(&trial, limit_case->speed_max_kmh, runner_params(USUAL_HEART, seed));

    run_trial(&trial);

    assert_all_steps_finished(&trial, trial_name);
    for (uint8_t step = 2; step <= STEP_COUNT; step++) {
        assert_step_entered_in_time(&trial, step, entry_limit_s(limit_case, step), trial_name);
    }
}

void test_hr_enters_range_after_each_step_change(void)
{
    for (size_t index = 0; index < sizeof(SPEED_LIMIT_CASES) / sizeof(SPEED_LIMIT_CASES[0]); index++) {
        for (uint32_t seed = 1; seed <= SEED_COUNT; seed++) {
            assert_trial(&SPEED_LIMIT_CASES[index], seed);
        }
    }
}

// A full estimated jump took this runner to 11 km/h and well above the range
void test_first_fast_step_does_not_overshoot(void)
{
    for (uint32_t seed = 1; seed <= SEED_COUNT; seed++) {
        trial_t trial;
        start_trial(&trial, 11.0f, runner_params(STRONG_HEART, seed));
        uint8_t highest_hr_bpm = 0;
        while (trial.sim.now_s < RUN_END_S && trial.status.step <= FIRST_FAST_STEP) {
            trial.status = workout_sim_run_second(&trial.sim);
            uint8_t hr_bpm = runner_sim_hr_bpm(&trial.sim.runner);
            if (trial.status.step == FIRST_FAST_STEP && hr_bpm > highest_hr_bpm) highest_hr_bpm = hr_bpm;
        }
        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(138, highest_hr_bpm);
        TEST_ASSERT_LESS_OR_EQUAL_UINT8(HIGHEST_ALLOWED_HR_BPM, highest_hr_bpm);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hr_enters_range_after_each_step_change);
    RUN_TEST(test_first_fast_step_does_not_overshoot);
    return UNITY_END();
}
