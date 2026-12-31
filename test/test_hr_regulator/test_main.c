// Heart rate regulator fed with constant heart rate: step size, command gap, speed limits and the
// ramp below 5 km/h; setUp starts a fresh regulator, nothing else to clean up.
// Run: pio test -e native -f test_hr_regulator
#include <math.h>
#include <unity.h>
#include "hr_regulator.h"

#define FLOAT_TOLERANCE 0.001f
#define HR_LOW 117
#define HR_HIGH 137
#define MAX_KMH 11.0f
#define FLOOR_KMH 1.6f
#define SAMPLE_PERIOD_MS 1000
#define COMMAND_CAPACITY 32

static hr_reg_t regulator;
static float max_kmh;

// Constant heart rate fed every second, hr_reg_step called after every sample
typedef struct {
    uint8_t hr_bpm;
    float current_kmh;
    uint32_t from_ms;
    uint32_t duration_ms;
} constant_run_t;

typedef struct {
    uint32_t at_ms;
    float kmh;
} command_t;

void setUp(void)
{
    hr_reg_init(&regulator, &HR_REG_DEFAULT_PARAMS, HR_LOW, HR_HIGH);
    max_kmh = MAX_KMH;
}

void tearDown(void) {}

static bool step_at(hr_reg_t *reg, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    hr_reg_input_t input = {
        .now_ms = now_ms, .current_kmh = current_kmh, .floor_kmh = FLOOR_KMH, .max_kmh = max_kmh,
    };
    return hr_reg_step(reg, &input, target_kmh);
}

static bool sample_and_step(uint8_t hr_bpm, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    hr_reg_add_sample(&regulator, hr_bpm, now_ms);
    return step_at(&regulator, now_ms, current_kmh, target_kmh);
}

// Speed stays at run->current_kmh; stops at the first command
static bool first_command(const constant_run_t *run, command_t *command)
{
    for (uint32_t now_ms = run->from_ms; now_ms < run->from_ms + run->duration_ms; now_ms += SAMPLE_PERIOD_MS) {
        if (sample_and_step(run->hr_bpm, now_ms, run->current_kmh, &command->kmh)) {
            command->at_ms = now_ms;
            return true;
        }
    }
    return false;
}

// Speed follows every command, as a treadmill that executes it at once
static uint8_t follow_commands(const constant_run_t *run, command_t *commands, float *final_kmh)
{
    uint8_t count = 0;
    float current_kmh = run->current_kmh;
    for (uint32_t now_ms = run->from_ms; now_ms < run->from_ms + run->duration_ms; now_ms += SAMPLE_PERIOD_MS) {
        float target_kmh;
        if (sample_and_step(run->hr_bpm, now_ms, current_kmh, &target_kmh) && count < COMMAND_CAPACITY) {
            commands[count++] = (command_t){ .at_ms = now_ms, .kmh = target_kmh };
            current_kmh = target_kmh;
        }
    }
    *final_kmh = current_kmh;
    return count;
}

void test_center_zone_sends_nothing_for_5_min(void)
{
    constant_run_t run = { .hr_bpm = 128, .current_kmh = 7.0f, .from_ms = 0, .duration_ms = 300000 };
    command_t command;

    TEST_ASSERT_FALSE(first_command(&run, &command));
}

void test_below_range_first_command_at_most_0_5(void)
{
    constant_run_t run = { .hr_bpm = 100, .current_kmh = 6.0f, .from_ms = 0, .duration_ms = 20000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_TRUE(command.kmh > 6.0f);
    TEST_ASSERT_TRUE(command.kmh <= 6.5f + FLOAT_TOLERANCE);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, roundf(command.kmh * 10.0f), command.kmh * 10.0f);
}

void test_in_range_command_is_0_1(void)
{
    constant_run_t run = { .hr_bpm = 120, .current_kmh = 7.0f, .from_ms = 0, .duration_ms = 120000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;

    uint8_t count = follow_commands(&run, commands, &final_kmh);

    TEST_ASSERT_TRUE(count > 0);
    float previous_kmh = 7.0f;
    for (uint8_t i = 0; i < count; i++) {
        TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 0.1f, fabsf(commands[i].kmh - previous_kmh));
        previous_kmh = commands[i].kmh;
    }
}

// One cycle with this Ki moves the setpoint past both step limits
static void init_with_high_ki(void)
{
    hr_reg_params_t params = HR_REG_DEFAULT_PARAMS;
    params.ki_kmh_per_bpm_s = 0.005f;
    hr_reg_init(&regulator, &params, HR_LOW, HR_HIGH);
}

void test_out_of_range_step_clipped_to_0_5(void)
{
    init_with_high_ki();
    constant_run_t run = { .hr_bpm = 90, .current_kmh = 6.0f, .from_ms = 0, .duration_ms = 20000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 6.5f, command.kmh);
}

void test_in_range_step_clipped_to_0_1(void)
{
    init_with_high_ki();
    constant_run_t run = { .hr_bpm = 120, .current_kmh = 7.0f, .from_ms = 0, .duration_ms = 20000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 7.1f, command.kmh);
}

void test_out_of_range_slow_down_clipped_to_0_5(void)
{
    init_with_high_ki();
    constant_run_t run = { .hr_bpm = 150, .current_kmh = 8.0f, .from_ms = 0, .duration_ms = 20000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 7.5f, command.kmh);
}

void test_commands_at_least_15_s_apart(void)
{
    constant_run_t run = { .hr_bpm = 90, .current_kmh = 6.0f, .from_ms = 0, .duration_ms = 120000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;

    uint8_t count = follow_commands(&run, commands, &final_kmh);

    TEST_ASSERT_TRUE(count > 1);
    for (uint8_t i = 1; i < count; i++) {
        TEST_ASSERT_TRUE(commands[i].at_ms - commands[i - 1].at_ms >= 15000);
    }
}

void test_above_range_slows_down(void)
{
    constant_run_t run = { .hr_bpm = 150, .current_kmh = 8.0f, .from_ms = 0, .duration_ms = 30000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_TRUE(command.kmh < 8.0f);
    TEST_ASSERT_TRUE(command.kmh >= 7.5f - FLOAT_TOLERANCE);
}

void test_no_samples_no_change(void)
{
    uint8_t command_count = 0;
    for (uint32_t now_ms = 0; now_ms < 60000; now_ms += SAMPLE_PERIOD_MS) {
        float target_kmh;
        if (step_at(&regulator, now_ms, 6.0f, &target_kmh)) {
            command_count++;
        }
    }
    float average_bpm;

    TEST_ASSERT_EQUAL_UINT8(0, command_count);
    TEST_ASSERT_FALSE(hr_reg_average_bpm(&regulator, 60000, &average_bpm));
}

void test_output_never_above_max(void)
{
    constant_run_t run = { .hr_bpm = 90, .current_kmh = 10.9f, .from_ms = 0, .duration_ms = 30000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, command.kmh);
}

void test_output_never_below_floor(void)
{
    constant_run_t run = { .hr_bpm = 170, .current_kmh = 1.7f, .from_ms = 0, .duration_ms = 30000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&run, &command));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.6f, command.kmh);
}

void test_max_held_3_min_does_not_wind_up(void)
{
    constant_run_t at_max = { .hr_bpm = 100, .current_kmh = 11.0f, .from_ms = 0, .duration_ms = 180000 };
    command_t commands[COMMAND_CAPACITY];
    float held_kmh;
    follow_commands(&at_max, commands, &held_kmh);
    constant_run_t above_center = { .hr_bpm = 133, .current_kmh = held_kmh, .from_ms = 180000, .duration_ms = 30000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&above_center, &command));
    TEST_ASSERT_TRUE(command.kmh < 11.0f);
}

void test_resync_takes_telemetry_speed(void)
{
    constant_run_t before = { .hr_bpm = 120, .current_kmh = 6.0f, .from_ms = 0, .duration_ms = 30000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;
    follow_commands(&before, commands, &final_kmh);
    hr_reg_resync(&regulator);
    constant_run_t after = { .hr_bpm = 120, .current_kmh = 8.0f, .from_ms = 30000, .duration_ms = 60000 };
    command_t command;

    TEST_ASSERT_TRUE(first_command(&after, &command));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.1f, command.kmh);
}

void test_last_cycle_reports_increments(void)
{
    constant_run_t run = { .hr_bpm = 100, .current_kmh = 6.0f, .from_ms = 0, .duration_ms = 10000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;
    follow_commands(&run, commands, &final_kmh);

    TEST_ASSERT_TRUE(hr_reg_last_cycle(&regulator).dv_i_kmh > 0.0f);
}

static void assert_commands(const command_t *expected, uint8_t expected_count, const command_t *commands, uint8_t count)
{
    for (uint8_t i = 0; i < expected_count && i < count; i++) {
        TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, expected[i].kmh, commands[i].kmh);
        TEST_ASSERT_EQUAL_UINT32(expected[i].at_ms, commands[i].at_ms);
    }
    TEST_ASSERT_EQUAL_UINT8(expected_count, count);
}

void test_ramp_speeds_up_every_10_s_to_5_kmh(void)
{
    constant_run_t run = { .hr_bpm = 90, .current_kmh = 1.6f, .from_ms = 0, .duration_ms = 70000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;

    uint8_t count = follow_commands(&run, commands, &final_kmh);

    const command_t expected[] = {
        { 0, 2.5f }, { 10000, 3.0f }, { 20000, 3.5f }, { 30000, 4.0f },
        { 40000, 4.5f }, { 50000, 5.0f }, { 65000, 5.5f },
    };
    assert_commands(expected, 7, commands, count);
}

void test_ramp_just_below_range_keeps_smaller_steps(void)
{
    constant_run_t run = { .hr_bpm = 116, .current_kmh = 1.6f, .from_ms = 0, .duration_ms = 25000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;

    uint8_t count = follow_commands(&run, commands, &final_kmh);

    const command_t expected[] = { { 0, 2.5f }, { 10000, 2.8f }, { 20000, 3.1f } };
    assert_commands(expected, 3, commands, count);
}

void test_no_ramp_at_low_limit(void)
{
    constant_run_t run = { .hr_bpm = 117, .current_kmh = 1.6f, .from_ms = 0, .duration_ms = 20000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;

    uint8_t count = follow_commands(&run, commands, &final_kmh);

    const command_t expected[] = { { 0, 1.7f }, { 15000, 1.8f } };
    assert_commands(expected, 2, commands, count);
}

void test_ramp_stops_at_max_below_2_5(void)
{
    max_kmh = 2.3f;
    constant_run_t run = { .hr_bpm = 90, .current_kmh = 1.6f, .from_ms = 0, .duration_ms = 60000 };
    command_t commands[COMMAND_CAPACITY];
    float final_kmh;

    uint8_t count = follow_commands(&run, commands, &final_kmh);

    const command_t expected[] = { { 0, 2.3f } };
    assert_commands(expected, 1, commands, count);
}

// The belt runs at 4.9 km/h whatever the regulator commands, so the next command slows it down
void test_slowing_down_in_ramp_keeps_15_s(void)
{
    command_t commands[COMMAND_CAPACITY];
    uint8_t count = 0;
    for (uint32_t now_ms = 0; now_ms < 20000; now_ms += SAMPLE_PERIOD_MS) {
        float current_kmh = now_ms == 0 ? 1.6f : 4.9f;
        float target_kmh;
        if (sample_and_step(116, now_ms, current_kmh, &target_kmh)) {
            commands[count++] = (command_t){ .at_ms = now_ms, .kmh = target_kmh };
        }
    }

    const command_t expected[] = { { 0, 2.5f }, { 15000, 4.4f } };
    assert_commands(expected, 2, commands, count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_center_zone_sends_nothing_for_5_min);
    RUN_TEST(test_below_range_first_command_at_most_0_5);
    RUN_TEST(test_in_range_command_is_0_1);
    RUN_TEST(test_out_of_range_step_clipped_to_0_5);
    RUN_TEST(test_in_range_step_clipped_to_0_1);
    RUN_TEST(test_out_of_range_slow_down_clipped_to_0_5);
    RUN_TEST(test_commands_at_least_15_s_apart);
    RUN_TEST(test_above_range_slows_down);
    RUN_TEST(test_no_samples_no_change);
    RUN_TEST(test_output_never_above_max);
    RUN_TEST(test_output_never_below_floor);
    RUN_TEST(test_max_held_3_min_does_not_wind_up);
    RUN_TEST(test_resync_takes_telemetry_speed);
    RUN_TEST(test_last_cycle_reports_increments);
    RUN_TEST(test_ramp_speeds_up_every_10_s_to_5_kmh);
    RUN_TEST(test_ramp_just_below_range_keeps_smaller_steps);
    RUN_TEST(test_no_ramp_at_low_limit);
    RUN_TEST(test_ramp_stops_at_max_below_2_5);
    RUN_TEST(test_slowing_down_in_ramp_keeps_15_s);
    return UNITY_END();
}
