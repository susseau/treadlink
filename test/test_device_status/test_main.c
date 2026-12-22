#include <unity.h>
#include "device_status.h"

void setUp(void) {}

void tearDown(void) {}

static led_state_t led_for(treadmill_link_t treadmill, bool garmin_connected, wifi_state_t wifi)
{
    device_status_t status = {
        .treadmill = treadmill,
        .garmin_connected = garmin_connected,
        .wifi = wifi,
    };
    return device_status_led(&status);
}

void test_led_both_connected(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_BOTH_CONNECTED,
                          led_for(TREADMILL_LINK_CONNECTED, true, WIFI_STATE_CONNECTED));
}

void test_led_treadmill_only(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_TREADMILL_ONLY,
                          led_for(TREADMILL_LINK_CONNECTED, false, WIFI_STATE_CONNECTED));
}

void test_led_treadmill_wins_over_ap_fallback(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_TREADMILL_ONLY,
                          led_for(TREADMILL_LINK_CONNECTED, false, WIFI_STATE_AP_FALLBACK));
}

void test_led_scanning(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_SCANNING,
                          led_for(TREADMILL_LINK_SCANNING, false, WIFI_STATE_CONNECTED));
}

void test_led_scanning_with_garmin(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_SCANNING,
                          led_for(TREADMILL_LINK_SCANNING, true, WIFI_STATE_CONNECTED));
}

void test_led_listening_blinks_like_scanning(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_SCANNING,
                          led_for(TREADMILL_LINK_LISTENING, false, WIFI_STATE_CONNECTED));
}

void test_led_listening_wins_over_ap_fallback(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_SCANNING,
                          led_for(TREADMILL_LINK_LISTENING, false, WIFI_STATE_AP_FALLBACK));
}

void test_led_ap_fallback_when_nothing_connected(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_WIFI_AP,
                          led_for(TREADMILL_LINK_DOWN, false, WIFI_STATE_AP_FALLBACK));
}

void test_led_ap_fallback_hidden_with_garmin(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_NO_CONNECTION,
                          led_for(TREADMILL_LINK_DOWN, true, WIFI_STATE_AP_FALLBACK));
}

void test_led_chosen_ap_mode_is_no_connection(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_NO_CONNECTION,
                          led_for(TREADMILL_LINK_DOWN, false, WIFI_STATE_AP));
}

void test_led_nothing_connected_is_no_connection(void)
{
    TEST_ASSERT_EQUAL_INT(LED_STATE_NO_CONNECTION,
                          led_for(TREADMILL_LINK_DOWN, false, WIFI_STATE_CONNECTED));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_led_both_connected);
    RUN_TEST(test_led_treadmill_only);
    RUN_TEST(test_led_treadmill_wins_over_ap_fallback);
    RUN_TEST(test_led_scanning);
    RUN_TEST(test_led_scanning_with_garmin);
    RUN_TEST(test_led_listening_blinks_like_scanning);
    RUN_TEST(test_led_listening_wins_over_ap_fallback);
    RUN_TEST(test_led_ap_fallback_when_nothing_connected);
    RUN_TEST(test_led_ap_fallback_hidden_with_garmin);
    RUN_TEST(test_led_chosen_ap_mode_is_no_connection);
    RUN_TEST(test_led_nothing_connected_is_no_connection);
    return UNITY_END();
}
