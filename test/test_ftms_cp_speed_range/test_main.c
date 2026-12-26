// FTMS Control Point with Supported Speed Range: Request Control on a nonzero range, the link closed and reopened while the treadmill self-test reports range 0; setUp resets the state and the fakes, nothing else to clean up.
// Run: pio test -e native -f test_ftms_cp_speed_range
#include <string.h>
#include <unity.h>
#include "ftms_cp.h"
#include "../support/ftms_cp_fakes.h"

void setUp(void)
{
    ftms_cp_fakes_reset();
}

void tearDown(void) {}

static int count_log(const char *text)
{
    int count = 0;
    for (int i = 0; i < log_count; i++) {
        if (strcmp(log_texts[i], text) == 0) {
            count++;
        }
    }
    return count;
}

static void test_nonzero_speed_range_requests_control(void)
{
    ftms_cp_on_speed_range(&cp, 1600, 0);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'I', "Treadmill max speed 1600");
    ftms_cp_tick(&cp, 3000);
    TEST_ASSERT_EQUAL_INT(0, close_link_count);
}

static void test_zero_speed_range_waits_without_request(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);

    TEST_ASSERT_EQUAL_INT(0, write_count);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(0, close_link_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
    assert_log(0, 'W', "Treadmill in self-test (speed range 0), reconnecting");
}

static void test_zero_speed_range_closes_link_after_3s(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);

    ftms_cp_tick(&cp, 2999);
    TEST_ASSERT_EQUAL_INT(0, close_link_count);

    ftms_cp_tick(&cp, 3000);
    TEST_ASSERT_EQUAL_INT(1, close_link_count);

    ftms_cp_tick(&cp, 3500);
    TEST_ASSERT_EQUAL_INT(1, close_link_count);
    TEST_ASSERT_EQUAL_INT(0, write_count);
}

static void test_reset_during_hold_cancels_close(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);

    ftms_cp_reset(&cp);
    ftms_cp_tick(&cp, 3000);

    TEST_ASSERT_EQUAL_INT(0, close_link_count);
}

static void test_failed_close_requests_control(void)
{
    close_link_result = false;
    ftms_cp_on_speed_range(&cp, 0, 0);

    ftms_cp_tick(&cp, 3000);

    TEST_ASSERT_EQUAL_INT(2, log_count);
    assert_log(1, 'E', "Treadmill link close failed, taking control anyway");
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
}

static void test_zero_speed_range_logs_once_per_series(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 4000);

    TEST_ASSERT_EQUAL_INT(0, write_count);
    TEST_ASSERT_EQUAL_INT(1, log_count);
}

static void test_nonzero_range_after_zero_starts_new_series(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 1600, 4000);
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 8000);

    TEST_ASSERT_EQUAL_INT(
        2, count_log("Treadmill in self-test (speed range 0), reconnecting"));
}

// The treadmill reported a zero range for 120 s, so the last zero requested control
static void give_up_on_zero_speed_range(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 119999);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 120000);
}

static void test_zero_speed_range_gives_up_after_120s(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 119999);
    TEST_ASSERT_EQUAL_INT(0, write_count);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 120000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cp_control(&cp));
    TEST_ASSERT_EQUAL_INT(2, log_count);
    assert_log(1, 'W', "Treadmill speed range still 0, taking control anyway");
}

static void test_zero_speed_range_after_giving_up_requests_control(void)
{
    give_up_on_zero_speed_range();
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 125000);

    TEST_ASSERT_EQUAL_INT(2, write_count);
    assert_request_control(1);
    TEST_ASSERT_EQUAL_INT(2, log_count);
}

static void test_zero_long_after_previous_zero_starts_new_series(void)
{
    ftms_cp_on_speed_range(&cp, 0, 0);
    ftms_cp_reset(&cp);
    ftms_cp_on_speed_range(&cp, 0, 120000);
    TEST_ASSERT_EQUAL_INT(1, write_count);
    assert_request_control(0);
    ftms_cp_reset(&cp);

    ftms_cp_on_speed_range(&cp, 0, 3600000);
    ftms_cp_tick(&cp, 3603000);

    TEST_ASSERT_EQUAL_INT(1, write_count);
    TEST_ASSERT_EQUAL_INT(3, log_count);
    assert_log(2, 'W', "Treadmill in self-test (speed range 0), reconnecting");
    TEST_ASSERT_EQUAL_INT(1, close_link_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_nonzero_speed_range_requests_control);
    RUN_TEST(test_zero_speed_range_waits_without_request);
    RUN_TEST(test_zero_speed_range_closes_link_after_3s);
    RUN_TEST(test_reset_during_hold_cancels_close);
    RUN_TEST(test_failed_close_requests_control);
    RUN_TEST(test_zero_speed_range_logs_once_per_series);
    RUN_TEST(test_nonzero_range_after_zero_starts_new_series);
    RUN_TEST(test_zero_speed_range_gives_up_after_120s);
    RUN_TEST(test_zero_speed_range_after_giving_up_requests_control);
    RUN_TEST(test_zero_long_after_previous_zero_starts_new_series);
    return UNITY_END();
}
