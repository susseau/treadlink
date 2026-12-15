#include <math.h>
#include <unity.h>
#include "hr_regulator.h"

#define FLOAT_TOLERANCE 0.001f
#define HR_LOW 117
#define HR_HIGH 137
#define MAX_KMH 11.0f
#define FLOOR_KMH 1.6f
#define SAMPLE_PERIOD_MS 1000
#define WARMUP_MS 30000

static hr_reg_t regulator;

void setUp(void)
{
    hr_reg_init(&regulator, &HR_REG_DEFAULT_PARAMS, HR_LOW, HR_HIGH);
}

void tearDown(void) {}

static void feed_ramp(hr_reg_t *reg, float start_bpm, float end_bpm)
{
    for (uint32_t now_ms = SAMPLE_PERIOD_MS; now_ms <= WARMUP_MS; now_ms += SAMPLE_PERIOD_MS) {
        float hr_bpm = start_bpm + (end_bpm - start_bpm) * (float)now_ms / (float)WARMUP_MS;
        hr_reg_add_sample(reg, (uint8_t)lroundf(hr_bpm), now_ms);
    }
}

static void feed_constant(hr_reg_t *reg, uint8_t hr_bpm)
{
    feed_ramp(reg, hr_bpm, hr_bpm);
}

static bool step_with_floor(hr_reg_t *reg, uint32_t now_ms, float current_kmh, float floor_kmh, float *target_kmh)
{
    hr_reg_input_t input = {
        .now_ms = now_ms, .current_kmh = current_kmh, .floor_kmh = floor_kmh, .max_kmh = MAX_KMH,
    };
    return hr_reg_step(reg, &input, target_kmh);
}

static bool step_with_max(hr_reg_t *reg, uint32_t now_ms, float current_kmh, float max_kmh, float *target_kmh)
{
    hr_reg_input_t input = {
        .now_ms = now_ms, .current_kmh = current_kmh, .floor_kmh = FLOOR_KMH, .max_kmh = max_kmh,
    };
    return hr_reg_step(reg, &input, target_kmh);
}

static bool step_at(hr_reg_t *reg, uint32_t now_ms, float current_kmh, float *target_kmh)
{
    return step_with_floor(reg, now_ms, current_kmh, FLOOR_KMH, target_kmh);
}

static float drop_after_constant_hr(uint8_t hr_bpm, float current_kmh)
{
    hr_reg_t reg;
    hr_reg_init(&reg, &HR_REG_DEFAULT_PARAMS, HR_LOW, HR_HIGH);
    feed_constant(&reg, hr_bpm);
    float target_kmh = current_kmh;
    TEST_ASSERT_TRUE(step_at(&reg, WARMUP_MS, current_kmh, &target_kmh));
    return current_kmh - target_kmh;
}

void test_in_range_with_flat_trend_keeps_speed(void)
{
    feed_constant(&regulator, 127);
    float target_kmh = 0.0f;

    TEST_ASSERT_FALSE(step_at(&regulator, WARMUP_MS, 7.0f, &target_kmh));
}

void test_below_range_speeds_up(void)
{
    feed_constant(&regulator, 100);
    float target_kmh = 0.0f;

    TEST_ASSERT_TRUE(step_at(&regulator, WARMUP_MS, 6.0f, &target_kmh));
    TEST_ASSERT_TRUE(target_kmh > 6.0f);
    TEST_ASSERT_TRUE(target_kmh <= 6.0f + HR_REG_DEFAULT_PARAMS.max_step_kmh + FLOAT_TOLERANCE);
}

void test_step_grows_with_distance_from_range(void)
{
    float drop_near_range = drop_after_constant_hr(142, 8.0f);
    float drop_far_from_range = drop_after_constant_hr(150, 8.0f);

    TEST_ASSERT_TRUE(drop_far_from_range > drop_near_range);
}

void test_above_range_slows_down(void)
{
    feed_constant(&regulator, 150);
    float target_kmh = 9.0f;

    TEST_ASSERT_TRUE(step_at(&regulator, WARMUP_MS, 9.0f, &target_kmh));
    TEST_ASSERT_TRUE(target_kmh < 9.0f);
}

void test_rising_trend_slows_before_leaving_range(void)
{
    feed_ramp(&regulator, 120.0f, 135.0f);
    float target_kmh = 8.0f;

    TEST_ASSERT_TRUE(step_at(&regulator, WARMUP_MS, 8.0f, &target_kmh));
    TEST_ASSERT_TRUE(target_kmh < 8.0f);
}

void test_falling_trend_above_range_holds(void)
{
    feed_ramp(&regulator, 150.0f, 139.0f);
    float target_kmh = 0.0f;

    TEST_ASSERT_FALSE(step_at(&regulator, WARMUP_MS, 6.0f, &target_kmh));
}

void test_output_never_above_max(void)
{
    feed_constant(&regulator, 60);
    float target_kmh = 0.0f;

    TEST_ASSERT_TRUE(step_at(&regulator, WARMUP_MS, 10.9f, &target_kmh));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, target_kmh);
}

void test_output_never_below_floor(void)
{
    feed_constant(&regulator, 180);
    float target_kmh = 0.0f;
    TEST_ASSERT_TRUE(step_at(&regulator, WARMUP_MS, 1.8f, &target_kmh));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.6f, target_kmh);

    hr_reg_t slowed_from_console;
    hr_reg_init(&slowed_from_console, &HR_REG_DEFAULT_PARAMS, HR_LOW, HR_HIGH);
    feed_constant(&slowed_from_console, 180);
    TEST_ASSERT_TRUE(step_with_floor(&slowed_from_console, WARMUP_MS, 1.3f, 1.2f, &target_kmh));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.2f, target_kmh);
}

void test_no_change_within_cycle(void)
{
    feed_constant(&regulator, 100);
    float target_kmh = 0.0f;
    TEST_ASSERT_TRUE(step_at(&regulator, 30000, 6.0f, &target_kmh));

    hr_reg_add_sample(&regulator, 100, 31000);
    hr_reg_add_sample(&regulator, 100, 32000);

    TEST_ASSERT_FALSE(step_at(&regulator, 32000, target_kmh, &target_kmh));
}

void test_rise_limited_per_minute(void)
{
    feed_constant(&regulator, 60);
    float current_kmh = 1.6f;

    for (uint32_t now_ms = WARMUP_MS; now_ms < WARMUP_MS + 60000; now_ms += SAMPLE_PERIOD_MS) {
        if ((now_ms - WARMUP_MS) % 5000 == 0) {
            step_at(&regulator, now_ms, current_kmh, &current_kmh);
        }
        hr_reg_add_sample(&regulator, 60, now_ms + SAMPLE_PERIOD_MS);
    }

    TEST_ASSERT_TRUE(current_kmh > 1.6f);
    TEST_ASSERT_TRUE(current_kmh <= 1.6f + HR_REG_DEFAULT_PARAMS.max_rise_kmh_per_min + 0.1f);
}

void test_no_samples_no_change(void)
{
    float target_kmh = 0.0f;

    TEST_ASSERT_FALSE(step_at(&regulator, WARMUP_MS, 6.0f, &target_kmh));
}

void test_output_rounded_to_tenth(void)
{
    feed_constant(&regulator, 100);
    float target_kmh = 0.0f;

    TEST_ASSERT_TRUE(step_at(&regulator, WARMUP_MS, 6.03f, &target_kmh));
    float tenths = target_kmh * 10.0f;
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, roundf(tenths), tenths);
}

void test_rounding_never_exceeds_max(void)
{
    feed_constant(&regulator, 60);
    float target_kmh = 0.0f;

    TEST_ASSERT_TRUE(step_with_max(&regulator, WARMUP_MS, 10.9f, 11.06f, &target_kmh));
    TEST_ASSERT_TRUE(target_kmh > 10.9f);
    TEST_ASSERT_TRUE(target_kmh <= 11.06f);
}

void test_rounding_never_goes_below_floor(void)
{
    feed_constant(&regulator, 180);
    float target_kmh = 0.0f;

    TEST_ASSERT_TRUE(step_with_floor(&regulator, WARMUP_MS, 1.8f, 1.64f, &target_kmh));
    TEST_ASSERT_TRUE(target_kmh < 1.8f);
    TEST_ASSERT_TRUE(target_kmh >= 1.64f);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_in_range_with_flat_trend_keeps_speed);
    RUN_TEST(test_below_range_speeds_up);
    RUN_TEST(test_step_grows_with_distance_from_range);
    RUN_TEST(test_above_range_slows_down);
    RUN_TEST(test_rising_trend_slows_before_leaving_range);
    RUN_TEST(test_falling_trend_above_range_holds);
    RUN_TEST(test_output_never_above_max);
    RUN_TEST(test_output_never_below_floor);
    RUN_TEST(test_no_change_within_cycle);
    RUN_TEST(test_rise_limited_per_minute);
    RUN_TEST(test_no_samples_no_change);
    RUN_TEST(test_output_rounded_to_tenth);
    RUN_TEST(test_rounding_never_exceeds_max);
    RUN_TEST(test_rounding_never_goes_below_floor);
    return UNITY_END();
}
