#include <unity.h>
#include "reconnect_policy.h"

static reconnect_policy_t policy;

void setUp(void)
{
    reconnect_policy_reset(&policy);
}

void tearDown(void) {}

void test_first_failure_waits_initial(void)
{
    TEST_ASSERT_EQUAL_UINT32(5000u, reconnect_policy_after_failure(&policy, 1000u));
}

void test_backoff_doubles_to_max(void)
{
    const uint32_t failure_ms[] = { 0u, 5000u, 15000u, 35000u, 75000u, 135000u };
    const uint32_t expected_delay_ms[] = { 5000u, 10000u, 20000u, 40000u, 60000u, 60000u };
    uint32_t delay_ms[6];
    for (int i = 0; i < 6; i++) {
        delay_ms[i] = reconnect_policy_after_failure(&policy, failure_ms[i]);
    }

    TEST_ASSERT_EQUAL_UINT32_ARRAY(expected_delay_ms, delay_ms, 6);
}

void test_before_ten_minutes_stays_fast(void)
{
    for (int i = 0; i < 5; i++) {
        reconnect_policy_after_failure(&policy, 0u);
    }

    TEST_ASSERT_EQUAL_UINT32(60000u, reconnect_policy_after_failure(&policy, 599999u));
}

void test_after_ten_minutes_waits_five(void)
{
    reconnect_policy_after_failure(&policy, 0u);

    TEST_ASSERT_EQUAL_UINT32(300000u, reconnect_policy_after_failure(&policy, 600000u));
    TEST_ASSERT_EQUAL_UINT32(300000u, reconnect_policy_after_failure(&policy, 900000u));
}

void test_reset_restarts_backoff(void)
{
    reconnect_policy_after_failure(&policy, 0u);
    reconnect_policy_after_failure(&policy, 600000u);
    reconnect_policy_reset(&policy);

    TEST_ASSERT_EQUAL_UINT32(5000u, reconnect_policy_after_failure(&policy, 2000000u));
}

void test_clock_wraps(void)
{
    reconnect_policy_after_failure(&policy, 0xFFFFF000u);

    TEST_ASSERT_EQUAL_UINT32(300000u, reconnect_policy_after_failure(&policy, 0xFFFFF000u + 600000u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_first_failure_waits_initial);
    RUN_TEST(test_backoff_doubles_to_max);
    RUN_TEST(test_before_ten_minutes_stays_fast);
    RUN_TEST(test_after_ten_minutes_waits_five);
    RUN_TEST(test_reset_restarts_backoff);
    RUN_TEST(test_clock_wraps);
    return UNITY_END();
}
