#include <unity.h>
#include "rsc_adv_policy.h"

void setUp(void) {}

void tearDown(void) {}

void test_advertises_when_garmin_absent_and_central_idle(void)
{
    TEST_ASSERT_TRUE(rsc_adv_policy_should_advertise(false, false));
}

void test_silent_while_garmin_connected(void)
{
    TEST_ASSERT_FALSE(rsc_adv_policy_should_advertise(true, false));
}

void test_silent_while_central_busy(void)
{
    TEST_ASSERT_FALSE(rsc_adv_policy_should_advertise(false, true));
}

void test_silent_while_garmin_connected_and_central_busy(void)
{
    TEST_ASSERT_FALSE(rsc_adv_policy_should_advertise(true, true));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_advertises_when_garmin_absent_and_central_idle);
    RUN_TEST(test_silent_while_garmin_connected);
    RUN_TEST(test_silent_while_central_busy);
    RUN_TEST(test_silent_while_garmin_connected_and_central_busy);
    return UNITY_END();
}
