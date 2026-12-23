#include <math.h>
#include <unity.h>
#include "treadmill_limits.h"

#define FLOAT_TOLERANCE 0.001f

static const treadmill_speed_limits_t LIMITS = {.speed_min_kmh = 1.6f, .speed_max_kmh = 11.0f};

void setUp(void) {}
void tearDown(void) {}

static control_request_t decide(const char *action, double speed_kmh, double incline_pct)
{
    control_command_t command = {.action = action, .speed_kmh = speed_kmh, .incline_pct = incline_pct};
    return treadmill_control_decide(&command, &LIMITS);
}

static void assert_speed(float expected_kmh, control_request_t request)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_SET_SPEED, request.kind);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, expected_kmh, request.speed_kmh);
}

static void assert_incline(int16_t expected_01pct, control_request_t request)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_SET_INCLINE, request.kind);
    TEST_ASSERT_EQUAL_INT16(expected_01pct, request.incline_01pct);
}

// KA-3: a command above the configured maximum is capped
static void test_speed_above_max_is_capped(void)
{
    assert_speed(11.0f, decide("set_speed", 14.0, NAN));
}

static void test_speed_below_min_is_raised(void)
{
    assert_speed(1.6f, decide("set_speed", 0.0, NAN));
}

static void test_speed_inside_limits_is_kept(void)
{
    assert_speed(8.4f, decide("set_speed", 8.4, NAN));
}

static void test_huge_speed_is_capped(void)
{
    assert_speed(11.0f, decide("set_speed", 1e300, NAN));
}

static void test_incline_above_max_is_capped(void)
{
    assert_incline(150, decide("set_incline", NAN, 20.0));
}

static void test_incline_below_min_is_raised(void)
{
    assert_incline(-50, decide("set_incline", NAN, -9.0));
}

static void test_incline_inside_limits_is_kept(void)
{
    assert_incline(25, decide("set_incline", NAN, 2.5));
}

static void test_incline_is_rounded_to_tenth(void)
{
    assert_incline(23, decide("set_incline", NAN, 2.26));
}

static void test_negative_incline_is_rounded_to_tenth(void)
{
    assert_incline(-23, decide("set_incline", NAN, -2.26));
}

static void test_start_needs_no_value(void)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_START, decide("start", NAN, NAN).kind);
}

static void test_stop_needs_no_value(void)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_STOP, decide("stop", NAN, NAN).kind);
}

static void test_unknown_action_is_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_INVALID, decide("noop", 5.0, NAN).kind);
}

static void test_missing_action_is_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_INVALID, decide(NULL, 5.0, NAN).kind);
}

static void test_speed_without_value_is_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_INVALID, decide("set_speed", NAN, 2.0).kind);
}

static void test_incline_without_value_is_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(CONTROL_INVALID, decide("set_incline", 5.0, NAN).kind);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_speed_above_max_is_capped);
    RUN_TEST(test_speed_below_min_is_raised);
    RUN_TEST(test_speed_inside_limits_is_kept);
    RUN_TEST(test_huge_speed_is_capped);
    RUN_TEST(test_incline_above_max_is_capped);
    RUN_TEST(test_incline_below_min_is_raised);
    RUN_TEST(test_incline_inside_limits_is_kept);
    RUN_TEST(test_incline_is_rounded_to_tenth);
    RUN_TEST(test_negative_incline_is_rounded_to_tenth);
    RUN_TEST(test_start_needs_no_value);
    RUN_TEST(test_stop_needs_no_value);
    RUN_TEST(test_unknown_action_is_invalid);
    RUN_TEST(test_missing_action_is_invalid);
    RUN_TEST(test_speed_without_value_is_invalid);
    RUN_TEST(test_incline_without_value_is_invalid);
    return UNITY_END();
}
