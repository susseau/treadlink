#include <unity.h>
#include "speed_limits.h"

#define FLOAT_TOLERANCE 0.001f

void setUp(void) {}
void tearDown(void) {}

// KA-3: a command above the configured maximum is capped
static void test_clamp_caps_at_max(void)
{
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, speed_limits_clamp_kmh(14.0f, 1.6f, 11.0f));
}

static void test_clamp_raises_to_floor(void)
{
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.6f, speed_limits_clamp_kmh(0.0f, 1.6f, 11.0f));
}

static void test_clamp_keeps_value_inside(void)
{
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.4f, speed_limits_clamp_kmh(8.4f, 1.6f, 11.0f));
}

static void test_clamp_accepts_console_floor_below_min(void)
{
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.2f, speed_limits_clamp_kmh(1.0f, 1.2f, 11.0f));
}

// KA-4: 11 km/h on a mph treadmill is 6.84 mph
static void test_units_in_mph_mode(void)
{
    TEST_ASSERT_EQUAL_UINT16(684, speed_limits_to_treadmill_units(11.0f, true));
}

static void test_units_in_kmh_mode(void)
{
    TEST_ASSERT_EQUAL_UINT16(1100, speed_limits_to_treadmill_units(11.0f, false));
}

static void test_units_round_to_nearest(void)
{
    TEST_ASSERT_EQUAL_UINT16(99, speed_limits_to_treadmill_units(1.6f, true));
}

static void test_units_negative_gives_zero(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, speed_limits_to_treadmill_units(-1.0f, false));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_clamp_caps_at_max);
    RUN_TEST(test_clamp_raises_to_floor);
    RUN_TEST(test_clamp_keeps_value_inside);
    RUN_TEST(test_clamp_accepts_console_floor_below_min);
    RUN_TEST(test_units_in_mph_mode);
    RUN_TEST(test_units_in_kmh_mode);
    RUN_TEST(test_units_round_to_nearest);
    RUN_TEST(test_units_negative_gives_zero);
    return UNITY_END();
}
