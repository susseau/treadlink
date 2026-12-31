// Tuning of the heart rate regulator checked by one-step workouts on the simulated runner, and the
// simulator itself; every scenario builds its own simulation, nothing to clean up.
// Run: pio test -e native -f test_regulator_sim
#include <stdio.h>
#include <unity.h>
#include "run_metrics.h"
#include "runner_sim.h"
#include "step_regulator.h"
#include "workout.h"
#include "workout_sim.h"

#define SIM_STEP_MS 1000
#define FLOAT_TOLERANCE 0.001f
#define KA1_DURATION_S 2160
#define KA1_MEAN_FROM_S 960
#define KA4_DURATION_S 600
#define RAMP_SEED_COUNT 20
#define SPEED_MIN_KMH 1.6f
#define SLOWDOWN_AT_S 60
#define SLOWDOWN_HR_BPM 165.0f  // above the 150 bpm limit of the workout, so the belt drops to the minimum

typedef struct {
    uint8_t hr_low, hr_high;
    uint32_t duration_s;
    uint32_t mean_from_s;
    uint8_t hr_max_bpm;
} scenario_t;

// The simulation keeps a pointer to the metrics: do not copy or move this struct after start_workout
typedef struct {
    workout_sim_t sim;
    run_metrics_t metrics;
} measured_sim_t;

typedef struct {
    char text[16];
} trial_name_t;

// Climb to 5 km/h, noted from the start of the climb
typedef struct {
    bool belt_reached_min;
    bool started;
    uint32_t started_at_s;
    bool reached_5_kmh;
    uint32_t time_to_5_kmh_s;
    uint8_t highest_hr_bpm;
} ramp_t;

typedef struct {
    float hr_per_kmh;
    float hr_rest_bpm;  // puts 127 bpm at 7 km/h for this gain
} grid_gain_t;

typedef struct {
    float tau_rise_s;
    float tau_fall_s;  // 1.3 x tau_rise_s
} grid_tau_t;

static const scenario_t KA1_SCENARIO = { 115, 138, KA1_DURATION_S, KA1_MEAN_FROM_S, 180 };
static const scenario_t KA4_SCENARIO = { 138, 148, KA4_DURATION_S, 0, 180 };
static const scenario_t RAMP_FROM_START_SCENARIO = { 115, 138, 600, 0, 180 };
static const scenario_t RAMP_AFTER_SLOWDOWN_SCENARIO = { 115, 138, 900, 0, 150 };

static const grid_gain_t GRID_GAINS[] = { { 5.0f, 92.0f }, { 10.0f, 57.0f } };
static const grid_tau_t GRID_TAUS[] = { { 40.0f, 52.0f }, { 90.0f, 117.0f } };
static const uint32_t GRID_SEEDS[] = { 1, 2, 3 };
#define GRID_TREADMILL_DELAY_MS 5000

void setUp(void) {}
void tearDown(void) {}

static runner_sim_params_t default_sim_params(void)
{
    return (runner_sim_params_t){
        .hr_rest_bpm = 78.0f,
        .hr_per_kmh = 7.0f,
        .tau_rise_s = 60.0f,
        .tau_fall_s = 80.0f,
        .noise_bpm = 2.0f,
        .hr_refresh_ms = 5000,
        .treadmill_delay_ms = 3000,
        .seed = 1,
    };
}

static runner_sim_params_t seeded_sim_params(uint32_t seed)
{
    runner_sim_params_t params = default_sim_params();
    params.seed = seed;
    return params;
}

static run_metrics_t init_metrics(const scenario_t *scenario)
{
    run_metrics_t metrics;
    run_metrics_init(&metrics, (run_metrics_range_t){ scenario->hr_low, scenario->hr_high, scenario->mean_from_s });
    return metrics;
}

// The scenario as a one-step workout, measured from the first second
static void start_workout(measured_sim_t *measured, const scenario_t *scenario, const workout_sim_runner_t *runner)
{
    workout_sim_init(&measured->sim, runner);
    workout_plan_t plan = {
        .steps = { { .hr_low = scenario->hr_low, .hr_high = scenario->hr_high, .duration_s = scenario->duration_s } },
        .step_count = 1,
    };
    workout_limits_t limits = {
        .speed_max_kmh = 11.0f, .speed_min_kmh = SPEED_MIN_KMH, .hr_max_bpm = scenario->hr_max_bpm,
    };
    TEST_ASSERT_EQUAL_INT(WORKOUT_START_OK, workout_sim_start(&measured->sim, &plan, &limits));
    measured->metrics = init_metrics(scenario);
    workout_sim_measure(&measured->sim, &measured->metrics);
}

static run_metrics_t run_workout(const scenario_t *scenario, const workout_sim_runner_t *runner)
{
    measured_sim_t measured;
    start_workout(&measured, scenario, runner);

    while (measured.sim.now_s < scenario->duration_s) {
        workout_sim_run_second(&measured.sim);
    }
    return measured.metrics;
}

// The same scenario led by the step regulator; its commands are not measured
static run_metrics_t run_step_regulator(const scenario_t *scenario, const workout_sim_runner_t *runner)
{
    runner_sim_t sim;
    runner_sim_init(&sim, &runner->params, runner->speed_kmh, runner->hr_bpm);
    step_reg_t regulator;
    step_reg_init(&regulator, scenario->hr_low, scenario->hr_high);
    run_metrics_t metrics = init_metrics(scenario);

    for (uint32_t now_s = 1; now_s <= scenario->duration_s; now_s++) {
        uint32_t now_ms = now_s * SIM_STEP_MS;
        runner_sim_advance(&sim, now_ms);
        uint8_t hr_bpm = runner_sim_hr_bpm(&sim);
        float speed_kmh = runner_sim_speed_kmh(&sim);
        run_metrics_note_second(&metrics, (run_metrics_second_t){ now_s, hr_bpm, speed_kmh });

        step_reg_add_sample(&regulator, hr_bpm, now_ms);
        float target_kmh;
        if (step_reg_step(&regulator, now_ms, speed_kmh, &target_kmh)) {
            runner_sim_command(&sim, target_kmh, now_ms);
        }
    }
    return metrics;
}

// KA-1 scenario: 36 min with the 115-138 target, started at 6.0 km/h
static run_metrics_t run_ka1_scenario(const runner_sim_params_t *params)
{
    workout_sim_runner_t runner = { .params = *params, .speed_kmh = 6.0f, .hr_bpm = 90.0f };
    return run_workout(&KA1_SCENARIO, &runner);
}

static void assert_ka3(const runner_sim_params_t *params)
{
    char combination[64];
    snprintf(combination, sizeof(combination), "gain %.0f tau %.0f seed %u",
             (double)params->hr_per_kmh, (double)params->tau_rise_s, (unsigned)params->seed);

    run_metrics_t metrics = run_ka1_scenario(params);

    TEST_ASSERT_TRUE_MESSAGE(metrics.entered_range, combination);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(360, metrics.first_entry_s, combination);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(60, metrics.longest_outside_after_entry_s, combination);
    TEST_ASSERT_TRUE_MESSAGE(metrics.highest_speed_kmh <= 11.0f + FLOAT_TOLERANCE, combination);
}

static runner_sim_params_t grid_sim_params(grid_gain_t gain, grid_tau_t tau, uint32_t seed)
{
    runner_sim_params_t params = default_sim_params();
    params.hr_per_kmh = gain.hr_per_kmh;
    params.hr_rest_bpm = gain.hr_rest_bpm;
    params.tau_rise_s = tau.tau_rise_s;
    params.tau_fall_s = tau.tau_fall_s;
    params.treadmill_delay_ms = GRID_TREADMILL_DELAY_MS;
    params.seed = seed;
    return params;
}

// Noise-free runner at a steady heart rate whose treadmill takes the new speed at once
static void init_steady_sim(runner_sim_t *sim, float start_kmh, float start_hr_bpm)
{
    runner_sim_params_t params = default_sim_params();
    params.noise_bpm = 0.0f;
    params.treadmill_delay_ms = 0;
    runner_sim_init(sim, &params, start_kmh, start_hr_bpm);
}

// Heart rate read 60 s after the speed changes from a steady state
static int hr_60_s_after_speed_change(float from_kmh, float steady_hr_bpm, float to_kmh)
{
    runner_sim_t sim;
    init_steady_sim(&sim, from_kmh, steady_hr_bpm);
    runner_sim_command(&sim, to_kmh, 0);
    runner_sim_advance(&sim, 60000);
    return runner_sim_hr_bpm(&sim);
}

void test_ka1_default_model_reaches_and_holds_center(void)
{
    runner_sim_params_t params = default_sim_params();

    run_metrics_t metrics = run_ka1_scenario(&params);

    TEST_ASSERT_TRUE(metrics.entered_range);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(240, metrics.first_entry_s);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(30, metrics.longest_outside_after_entry_s);
    TEST_ASSERT_FLOAT_WITHIN(4.0f, 126.5f, run_metrics_mean_hr_bpm(&metrics));
}

void test_ka2_few_small_spaced_commands_in_range(void)
{
    runner_sim_params_t params = default_sim_params();

    run_metrics_t metrics = run_ka1_scenario(&params);

    TEST_ASSERT_TRUE(metrics.entered_range);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(8, metrics.direction_changes_after_entry);
    TEST_ASSERT_TRUE(metrics.largest_step_in_range_kmh <= 0.1f + FLOAT_TOLERANCE);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(15, metrics.shortest_command_gap_s);
}

void test_ka3_robustness_grid(void)
{
    for (size_t gain = 0; gain < sizeof(GRID_GAINS) / sizeof(GRID_GAINS[0]); gain++) {
        for (size_t tau = 0; tau < sizeof(GRID_TAUS) / sizeof(GRID_TAUS[0]); tau++) {
            for (size_t seed = 0; seed < sizeof(GRID_SEEDS) / sizeof(GRID_SEEDS[0]); seed++) {
                runner_sim_params_t params = grid_sim_params(GRID_GAINS[gain], GRID_TAUS[tau], GRID_SEEDS[seed]);
                assert_ka3(&params);
            }
        }
    }
}

void test_ka4_rise_from_below_range_beats_step_regulator(void)
{
    workout_sim_runner_t runner = { .params = default_sim_params(), .speed_kmh = 7.0f, .hr_bpm = 127.0f };

    run_metrics_t workout_metrics = run_workout(&KA4_SCENARIO, &runner);
    run_metrics_t baseline_metrics = run_step_regulator(&KA4_SCENARIO, &runner);

    TEST_ASSERT_TRUE(workout_metrics.settled);
    TEST_ASSERT_TRUE(baseline_metrics.settled);
    TEST_ASSERT_LESS_THAN_UINT32(baseline_metrics.settled_since_s, workout_metrics.settled_since_s);
    TEST_ASSERT_TRUE(workout_metrics.largest_step_outside_kmh <= 0.5f + FLOAT_TOLERANCE);
}

static void note_ramp_second(ramp_t *ramp, const workout_sim_t *sim)
{
    uint8_t hr_bpm = runner_sim_hr_bpm(&sim->runner);
    if (hr_bpm > ramp->highest_hr_bpm) ramp->highest_hr_bpm = hr_bpm;

    bool is_at_5_kmh = runner_sim_speed_kmh(&sim->runner) >= 5.0f - FLOAT_TOLERANCE;
    if (is_at_5_kmh && !ramp->reached_5_kmh) {
        ramp->reached_5_kmh = true;
        ramp->time_to_5_kmh_s = sim->now_s - ramp->started_at_s;
    }
}

// The climb after a slowdown starts at the first reading below the range with the belt already
// down at the minimum: an earlier low reading would come from before the slowdown
static void note_slowdown_second(ramp_t *ramp, const workout_sim_t *sim)
{
    if (runner_sim_speed_kmh(&sim->runner) <= SPEED_MIN_KMH + FLOAT_TOLERANCE) ramp->belt_reached_min = true;
    if (ramp->belt_reached_min && runner_sim_hr_bpm(&sim->runner) < RAMP_AFTER_SLOWDOWN_SCENARIO.hr_low) {
        ramp->started = true;
        ramp->started_at_s = sim->now_s;
    }
}

static ramp_t run_ramp_from_start(uint32_t seed)
{
    workout_sim_runner_t runner = { .params = seeded_sim_params(seed), .speed_kmh = 1.6f, .hr_bpm = 89.2f };
    measured_sim_t measured;
    start_workout(&measured, &RAMP_FROM_START_SCENARIO, &runner);
    workout_sim_t *sim = &measured.sim;

    ramp_t ramp = { .started = true };
    while (sim->now_s < RAMP_FROM_START_SCENARIO.duration_s) {
        workout_sim_run_second(sim);
        note_ramp_second(&ramp, sim);
    }
    return ramp;
}

static ramp_t run_ramp_after_slowdown(uint32_t seed)
{
    workout_sim_runner_t runner = { .params = seeded_sim_params(seed), .speed_kmh = 7.0f, .hr_bpm = 127.0f };
    measured_sim_t measured;
    start_workout(&measured, &RAMP_AFTER_SLOWDOWN_SCENARIO, &runner);
    workout_sim_t *sim = &measured.sim;

    while (sim->now_s < SLOWDOWN_AT_S) {
        workout_sim_run_second(sim);
    }
    sim->runner.true_hr_bpm = SLOWDOWN_HR_BPM;

    ramp_t ramp = { 0 };
    while (sim->now_s < RAMP_AFTER_SLOWDOWN_SCENARIO.duration_s) {
        workout_sim_run_second(sim);
        if (!ramp.started) note_slowdown_second(&ramp, sim);
        if (ramp.started) note_ramp_second(&ramp, sim);
    }
    return ramp;
}

static trial_name_t trial_name(uint32_t seed)
{
    trial_name_t name;
    snprintf(name.text, sizeof(name.text), "seed %u", (unsigned)seed);
    return name;
}

static void assert_5_kmh_within(uint32_t limit_s, const ramp_t *ramp, uint32_t seed)
{
    trial_name_t trial = trial_name(seed);

    TEST_ASSERT_TRUE_MESSAGE(ramp->started, trial.text);
    TEST_ASSERT_TRUE_MESSAGE(ramp->reached_5_kmh, trial.text);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(limit_s, ramp->time_to_5_kmh_s, trial.text);
}

static void assert_hr_below_high_limit(const ramp_t *ramp, uint32_t seed)
{
    trial_name_t trial = trial_name(seed);

    TEST_ASSERT_TRUE_MESSAGE(ramp->started, trial.text);
    TEST_ASSERT_LESS_OR_EQUAL_UINT8_MESSAGE(138, ramp->highest_hr_bpm, trial.text);
}

void test_ramp_from_start_reaches_5_kmh_within_70_s(void)
{
    for (uint32_t seed = 1; seed <= RAMP_SEED_COUNT; seed++) {
        ramp_t ramp = run_ramp_from_start(seed);
        assert_5_kmh_within(70, &ramp, seed);
    }
}

void test_ramp_from_start_stays_below_high_limit(void)
{
    for (uint32_t seed = 1; seed <= RAMP_SEED_COUNT; seed++) {
        ramp_t ramp = run_ramp_from_start(seed);
        assert_hr_below_high_limit(&ramp, seed);
    }
}

void test_ramp_after_slowdown_reaches_5_kmh_within_80_s(void)
{
    for (uint32_t seed = 1; seed <= RAMP_SEED_COUNT; seed++) {
        ramp_t ramp = run_ramp_after_slowdown(seed);
        assert_5_kmh_within(80, &ramp, seed);
    }
}

void test_ramp_after_slowdown_stays_below_high_limit(void)
{
    for (uint32_t seed = 1; seed <= RAMP_SEED_COUNT; seed++) {
        ramp_t ramp = run_ramp_after_slowdown(seed);
        assert_hr_below_high_limit(&ramp, seed);
    }
}

void test_sim_repeats_reading_for_refresh_period(void)
{
    runner_sim_t sim;
    init_steady_sim(&sim, 6.0f, 120.0f);
    runner_sim_command(&sim, 10.0f, 0);

    runner_sim_advance(&sim, 1000);
    uint8_t first_reading_bpm = runner_sim_hr_bpm(&sim);
    for (uint32_t now_s = 2; now_s <= 5; now_s++) {
        runner_sim_advance(&sim, now_s * 1000);
        TEST_ASSERT_EQUAL_UINT8(first_reading_bpm, runner_sim_hr_bpm(&sim));
    }
    runner_sim_advance(&sim, 6000);

    TEST_ASSERT_GREATER_THAN_UINT8(first_reading_bpm, runner_sim_hr_bpm(&sim));
}

void test_sim_falls_slower_than_rises(void)
{
    int rise_bpm = hr_60_s_after_speed_change(6.0f, 120.0f, 8.0f) - 120;
    int fall_bpm = 134 - hr_60_s_after_speed_change(8.0f, 134.0f, 6.0f);

    TEST_ASSERT_GREATER_THAN_INT(0, fall_bpm);
    TEST_ASSERT_LESS_THAN_INT(rise_bpm, fall_bpm);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ka1_default_model_reaches_and_holds_center);
    RUN_TEST(test_ka2_few_small_spaced_commands_in_range);
    RUN_TEST(test_ka3_robustness_grid);
    RUN_TEST(test_ka4_rise_from_below_range_beats_step_regulator);
    RUN_TEST(test_ramp_from_start_reaches_5_kmh_within_70_s);
    RUN_TEST(test_ramp_from_start_stays_below_high_limit);
    RUN_TEST(test_ramp_after_slowdown_reaches_5_kmh_within_80_s);
    RUN_TEST(test_ramp_after_slowdown_stays_below_high_limit);
    RUN_TEST(test_sim_repeats_reading_for_refresh_period);
    RUN_TEST(test_sim_falls_slower_than_rises);
    return UNITY_END();
}
