#include <unity.h>
#include "wifi_policy.h"

static wifi_policy_t policy;

void setUp(void)
{
    wifi_policy_start(&policy, 0u);
}

void tearDown(void) {}

void test_no_fallback_before_30_s(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_KEEP, wifi_policy_tick(&policy, 29999u));
    TEST_ASSERT_FALSE(wifi_policy_ap_fallback(&policy));
}

void test_fallback_at_30_s(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_START_AP, wifi_policy_tick(&policy, 30000u));
    TEST_ASSERT_TRUE(wifi_policy_ap_fallback(&policy));
}

void test_fallback_starts_once(void)
{
    wifi_policy_tick(&policy, 30000u);

    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_KEEP, wifi_policy_tick(&policy, 90000u));
}

void test_failed_attempts_keep_clock(void)
{
    wifi_policy_lost_ip(&policy, 10000u);
    wifi_policy_lost_ip(&policy, 20000u);

    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_START_AP, wifi_policy_tick(&policy, 30000u));
}

void test_got_ip_without_fallback_keeps(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_KEEP, wifi_policy_got_ip(&policy));
    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_KEEP, wifi_policy_tick(&policy, 60000u));
}

void test_got_ip_in_fallback_stops_ap(void)
{
    wifi_policy_tick(&policy, 30000u);

    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_STOP_AP, wifi_policy_got_ip(&policy));
    TEST_ASSERT_FALSE(wifi_policy_ap_fallback(&policy));
}

void test_lost_ip_restarts_clock(void)
{
    wifi_policy_got_ip(&policy);
    wifi_policy_lost_ip(&policy, 100000u);

    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_KEEP, wifi_policy_tick(&policy, 129999u));
    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_START_AP, wifi_policy_tick(&policy, 130000u));
}

void test_retry_delay(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, wifi_policy_retry_delay_ms(&policy));

    wifi_policy_tick(&policy, 30000u);

    TEST_ASSERT_EQUAL_UINT32(60000u, wifi_policy_retry_delay_ms(&policy));
}

void test_clock_wraps(void)
{
    wifi_policy_start(&policy, 0xFFFFF000u);

    TEST_ASSERT_EQUAL_INT(WIFI_POLICY_START_AP, wifi_policy_tick(&policy, 0xFFFFF000u + 30000u));
}

void test_state_ap_mode(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_AP, wifi_state_select(true, false, false));
}

void test_state_sta_without_ip(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_CONNECTING, wifi_state_select(false, false, false));
}

void test_state_sta_with_ip(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_CONNECTED, wifi_state_select(false, false, true));
}

void test_state_fallback_after_timeout(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_AP_FALLBACK, wifi_state_select(false, true, false));
}

void test_state_fallback_after_failed_sta_start(void)
{
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_AP_FALLBACK, wifi_state_select(true, true, false));
}

void test_state_names(void)
{
    TEST_ASSERT_EQUAL_STRING("ap", wifi_state_name(WIFI_STATE_AP));
    TEST_ASSERT_EQUAL_STRING("connecting", wifi_state_name(WIFI_STATE_CONNECTING));
    TEST_ASSERT_EQUAL_STRING("connected", wifi_state_name(WIFI_STATE_CONNECTED));
    TEST_ASSERT_EQUAL_STRING("ap_fallback", wifi_state_name(WIFI_STATE_AP_FALLBACK));
    TEST_ASSERT_EQUAL_STRING("ap", wifi_state_name((wifi_state_t)99));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_no_fallback_before_30_s);
    RUN_TEST(test_fallback_at_30_s);
    RUN_TEST(test_fallback_starts_once);
    RUN_TEST(test_failed_attempts_keep_clock);
    RUN_TEST(test_got_ip_without_fallback_keeps);
    RUN_TEST(test_got_ip_in_fallback_stops_ap);
    RUN_TEST(test_lost_ip_restarts_clock);
    RUN_TEST(test_retry_delay);
    RUN_TEST(test_clock_wraps);
    RUN_TEST(test_state_ap_mode);
    RUN_TEST(test_state_sta_without_ip);
    RUN_TEST(test_state_sta_with_ip);
    RUN_TEST(test_state_fallback_after_timeout);
    RUN_TEST(test_state_fallback_after_failed_sta_start);
    RUN_TEST(test_state_names);
    return UNITY_END();
}
