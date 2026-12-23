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

#define SIM_STEP_MS 1000
#define START_KMH 6.0f
#define START_HR_BPM 90.0f
#define SEED_COUNT 20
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
    uint32_t fast_entry_limit_s;  // to 138-148
    uint32_t easy_entry_limit_s;  // to 115-138
} speed_limit_case_t;

typedef struct {
    uint32_t started_at_s;
    run_metrics_t metrics;
} step_run_t;

typedef struct {
    workout_sim_t sim;
    uint8_t step;                       // 1-based, as in the status
    step_run_t step_runs[STEP_COUNT];
} trial_t;

static const speed_limit_case_t SPEED_LIMIT_CASES[] = { { 11.0f, 75, 60 }, { 10.0f, 100, 60 } };

void setUp(void) {}
void tearDown(void) {}

static runner_sim_params_t runner_params(uint32_t seed)
{
    return (runner_sim_params_t){
        .hr_rest_bpm = 96.0f,
        .hr_per_kmh = 5.0f,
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

static void start_trial(trial_t *trial, float speed_max_kmh, uint32_t seed)
{
    memset(trial, 0, sizeof(*trial));
    workout_sim_runner_t runner = {
        .params = runner_params(seed), .speed_kmh = START_KMH, .hr_bpm = START_HR_BPM,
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
        workout_status_t status = workout_sim_run_second(&trial->sim);
        if (status.state == WORKOUT_FINISHED) return;
        if (status.step > trial->step) begin_step_run(trial, status.step);
    }
}

static void assert_all_steps_finished(const trial_t *trial, const char *trial_name)
{
    workout_status_t status = workout_get_status(&trial->sim.workout, trial->sim.now_s * SIM_STEP_MS);
    TEST_ASSERT_EQUAL_INT_MESSAGE(WORKOUT_FINISHED, status.state, trial_name);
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

static void assert_trial(const speed_limit_case_t *limit_case, uint32_t seed)
{
    char trial_name[40];
    snprintf(trial_name, sizeof(trial_name), "limit %.1f seed %u",
             (double)limit_case->speed_max_kmh, (unsigned)seed);
    trial_t trial;
    start_trial(&trial, limit_case->speed_max_kmh, seed);

    run_trial(&trial);

    assert_all_steps_finished(&trial, trial_name);
    for (uint8_t step = 2; step <= STEP_COUNT; step++) {
        uint32_t entry_limit_s = is_fast_step(step) ? limit_case->fast_entry_limit_s
                                                    : limit_case->easy_entry_limit_s;
        assert_step_entered_in_time(&trial, step, entry_limit_s, trial_name);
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hr_enters_range_after_each_step_change);
    return UNITY_END();
}
