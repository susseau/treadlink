#include <stdio.h>
#include <unity.h>
#include "hr_regulator.h"
#include "run_metrics.h"
#include "runner_sim.h"
#include "step_regulator.h"

#define SIM_STEP_MS 1000
#define FLOOR_KMH 1.6f
#define MAX_KMH 11.0f
#define START_KMH 6.0f
#define START_HR_BPM 90.0f
#define FLOAT_TOLERANCE 0.001f
#define KA1_DURATION_S 2160
#define KA1_MEAN_FROM_S 960
#define RANGE_CHANGE_AT_S 600
#define RANGE_CHANGE_END_S 1200

typedef struct {
    void *regulator;
    void (*add_sample)(void *regulator, uint8_t hr_bpm, uint32_t now_ms);
    bool (*step)(void *regulator, uint32_t now_ms, float current_kmh, float *target_kmh);
    bool (*is_average_in_range)(void *regulator, uint32_t now_ms, const run_metrics_t *metrics);
    void (*set_range)(void *regulator, uint8_t hr_low, uint8_t hr_high);
} controller_t;

typedef struct {
    runner_sim_t *sim;
    controller_t controller;
    run_metrics_t *metrics;
} closed_loop_t;

typedef struct {
    float hr_per_kmh;
    float hr_rest_bpm;  // puts 127 bpm at 7 km/h for this gain
} grid_gain_t;

typedef struct {
    float tau_rise_s;
    float tau_fall_s;  // 1.3 x tau_rise_s
} grid_tau_t;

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

// The same average and bounds the regulator picks its 0.1/0.5 km/h step limit with
static bool new_is_average_in_range(void *regulator, uint32_t now_ms, const run_metrics_t *metrics)
{
    float average_bpm;
    if (!hr_reg_average_bpm(regulator, now_ms, &average_bpm)) {
        return false;
    }
    return average_bpm >= (float)metrics->hr_low && average_bpm <= (float)metrics->hr_high;
}

static void new_set_range(void *regulator, uint8_t hr_low, uint8_t hr_high)
{
    hr_reg_set_range(regulator, hr_low, hr_high);
}

static controller_t new_controller(hr_reg_t *regulator)
{
    return (controller_t){ regulator, new_add_sample, new_step, new_is_average_in_range, new_set_range };
}

static void baseline_add_sample(void *regulator, uint8_t hr_bpm, uint32_t now_ms)
{
    step_reg_add_sample(regulator, hr_bpm, now_ms);
}

static bool baseline_step(void *regulator, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    return step_reg_step(regulator, now_ms, current_kmh, target_kmh);
}

// The step regulator commands only with its average outside the range
static bool baseline_is_average_in_range(void *regulator, uint32_t now_ms, const run_metrics_t *metrics)
{
    (void)regulator;
    (void)now_ms;
    (void)metrics;
    return false;
}

static void baseline_set_range(void *regulator, uint8_t hr_low, uint8_t hr_high)
{
    step_reg_set_range(regulator, hr_low, hr_high);
}

static controller_t baseline_controller(step_reg_t *regulator)
{
    return (controller_t){
        regulator, baseline_add_sample, baseline_step, baseline_is_average_in_range, baseline_set_range,
    };
}

static void run_second(const closed_loop_t *loop, uint32_t now_s)
{
    uint32_t now_ms = now_s * SIM_STEP_MS;
    runner_sim_advance(loop->sim, now_ms);
    uint8_t hr_bpm = runner_sim_hr_bpm(loop->sim);
    float speed_kmh = runner_sim_speed_kmh(loop->sim);
    run_metrics_note_second(loop->metrics, (run_metrics_second_t){ now_s, hr_bpm, speed_kmh });

    controller_t controller = loop->controller;
    controller.add_sample(controller.regulator, hr_bpm, now_ms);
    float target_kmh;
    if (!controller.step(controller.regulator, now_ms, speed_kmh, &target_kmh)) {
        return;
    }
    run_metrics_note_command(loop->metrics, (run_metrics_command_t){
        .now_s = now_s,
        .from_kmh = speed_kmh,
        .to_kmh = target_kmh,
        .avg_in_range = controller.is_average_in_range(controller.regulator, now_ms, loop->metrics),
    });
    runner_sim_command(loop->sim, target_kmh, now_ms);
}

// Runs the closed loop for (from_s, to_s]
static void run_loop(const closed_loop_t *loop, uint32_t from_s, uint32_t to_s)
{
    for (uint32_t now_s = from_s + 1; now_s <= to_s; now_s++) {
        run_second(loop, now_s);
    }
}

// KA-1 scenario: 36 min with the 115-138 target, started at 6.0 km/h
static run_metrics_t run_ka1_scenario(const runner_sim_params_t *params)
{
    runner_sim_t sim;
    runner_sim_init(&sim, params, START_KMH, START_HR_BPM);
    hr_reg_t regulator;
    hr_reg_init(&regulator, &HR_REG_DEFAULT_PARAMS, 115, 138);
    run_metrics_t metrics;
    run_metrics_init(&metrics, (run_metrics_range_t){ 115, 138, KA1_MEAN_FROM_S });

    closed_loop_t loop = { &sim, new_controller(&regulator), &metrics };
    run_loop(&loop, 0, KA1_DURATION_S);
    return metrics;
}

// 600 s in 115-138, then 600 s in 138-148; returns the measures of the second part
static run_metrics_t run_range_change(controller_t controller)
{
    runner_sim_params_t params = default_sim_params();
    runner_sim_t sim;
    runner_sim_init(&sim, &params, START_KMH, START_HR_BPM);
    run_metrics_t before_change;
    run_metrics_init(&before_change, (run_metrics_range_t){ 115, 138, 0 });
    closed_loop_t loop = { &sim, controller, &before_change };
    run_loop(&loop, 0, RANGE_CHANGE_AT_S);

    controller.set_range(controller.regulator, 138, 148);
    run_metrics_t after_change;
    run_metrics_init(&after_change, (run_metrics_range_t){ 138, 148, RANGE_CHANGE_AT_S });
    loop.metrics = &after_change;
    run_loop(&loop, RANGE_CHANGE_AT_S, RANGE_CHANGE_END_S);
    return after_change;
}

// Seconds from the range change to the start of the first 30 s in a row inside the new range
static uint32_t settle_time_s(const run_metrics_t *after_change)
{
    if (!after_change->settled) {
        return RANGE_CHANGE_END_S - RANGE_CHANGE_AT_S;
    }
    return after_change->settled_since_s - RANGE_CHANGE_AT_S;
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

void test_ka4_range_change_beats_step_regulator(void)
{
    hr_reg_t new_regulator;
    hr_reg_init(&new_regulator, &HR_REG_DEFAULT_PARAMS, 115, 138);
    step_reg_t baseline_regulator;
    step_reg_init(&baseline_regulator, 115, 138);

    run_metrics_t new_metrics = run_range_change(new_controller(&new_regulator));
    run_metrics_t baseline_metrics = run_range_change(baseline_controller(&baseline_regulator));

    TEST_ASSERT_LESS_THAN_UINT32(settle_time_s(&baseline_metrics), settle_time_s(&new_metrics));
    TEST_ASSERT_TRUE(new_metrics.largest_step_outside_kmh <= 0.5f + FLOAT_TOLERANCE);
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
    RUN_TEST(test_ka4_range_change_beats_step_regulator);
    RUN_TEST(test_sim_repeats_reading_for_refresh_period);
    RUN_TEST(test_sim_falls_slower_than_rises);
    return UNITY_END();
}
