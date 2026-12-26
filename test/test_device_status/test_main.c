// Device status rules: LED state and the sample shown by the panel; no shared state, nothing to clean up.
// Run: pio test -e native -f test_device_status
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

static device_status_t status_with_sample(treadmill_link_t treadmill)
{
    return (device_status_t){
        .treadmill = treadmill,
        .sample = {
            .speed_kmh = 8.0f,
            .distance_m = 1200,
            .incline_pct = 2.0f,
            .hr_bpm = 140,
            .elapsed_s = 600,
            .rsc = {
                .speed_256ths_mps = 569,
                .cadence_spm = 160,
                .total_distance_dm = 12000,
                .is_running = true,
            },
        },
    };
}

static void assert_sample_hidden(treadmill_link_t treadmill)
{
    telemetry_sample_t sample = device_status_visible(status_with_sample(treadmill)).sample;

    TEST_ASSERT_EQUAL_FLOAT(0.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(0, sample.distance_m);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, sample.incline_pct);
    TEST_ASSERT_EQUAL_UINT8(0, sample.hr_bpm);
    TEST_ASSERT_EQUAL_UINT16(0, sample.elapsed_s);
    TEST_ASSERT_EQUAL_UINT16(0, sample.rsc.speed_256ths_mps);
    TEST_ASSERT_EQUAL_UINT8(0, sample.rsc.cadence_spm);
    TEST_ASSERT_EQUAL_UINT32(0, sample.rsc.total_distance_dm);
    TEST_ASSERT_FALSE(sample.rsc.is_running);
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

void test_visible_keeps_sample_when_connected(void)
{
    telemetry_sample_t sample =
        device_status_visible(status_with_sample(TREADMILL_LINK_CONNECTED)).sample;

    TEST_ASSERT_EQUAL_FLOAT(8.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(1200, sample.distance_m);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, sample.incline_pct);
    TEST_ASSERT_EQUAL_UINT8(140, sample.hr_bpm);
    TEST_ASSERT_EQUAL_UINT16(600, sample.elapsed_s);
    TEST_ASSERT_EQUAL_UINT16(569, sample.rsc.speed_256ths_mps);
    TEST_ASSERT_EQUAL_UINT8(160, sample.rsc.cadence_spm);
    TEST_ASSERT_EQUAL_UINT32(12000, sample.rsc.total_distance_dm);
    TEST_ASSERT_TRUE(sample.rsc.is_running);
}

void test_visible_hides_sample_when_down(void)
{
    assert_sample_hidden(TREADMILL_LINK_DOWN);
}

void test_visible_hides_sample_when_scanning(void)
{
    assert_sample_hidden(TREADMILL_LINK_SCANNING);
}

void test_visible_hides_sample_when_listening(void)
{
    assert_sample_hidden(TREADMILL_LINK_LISTENING);
}

void test_visible_keeps_connections(void)
{
    device_status_t status = status_with_sample(TREADMILL_LINK_DOWN);
    status.garmin_connected = true;
    status.wifi = WIFI_STATE_AP_FALLBACK;
    status.control = (ftms_cp_status_t){.control = FTMS_CP_DENIED, .retry_in_ms = 2000};

    device_status_t visible = device_status_visible(status);

    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_DOWN, visible.treadmill);
    TEST_ASSERT_TRUE(visible.garmin_connected);
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_AP_FALLBACK, visible.wifi);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, visible.control.control);
    TEST_ASSERT_EQUAL_UINT32(2000, visible.control.retry_in_ms);
}

void test_visible_zeroes_speed_when_belt_stopped(void)
{
    device_status_t status = {
        .treadmill = TREADMILL_LINK_CONNECTED,
        .sample = {
            .speed_kmh = 3.0f,
            .distance_m = 420,
            .elapsed_s = 18,
            .belt_stopped = true,
            .rsc = {.cadence_spm = 150},
        },
    };

    telemetry_sample_t sample = device_status_visible(status).sample;

    TEST_ASSERT_EQUAL_FLOAT(0.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT8(0, sample.rsc.cadence_spm);
    TEST_ASSERT_EQUAL_UINT32(420, sample.distance_m);
    TEST_ASSERT_EQUAL_UINT16(18, sample.elapsed_s);
    TEST_ASSERT_TRUE(sample.belt_stopped);
}

void test_visible_hides_belt_stopped_when_down(void)
{
    device_status_t status = status_with_sample(TREADMILL_LINK_DOWN);
    status.sample.belt_stopped = true;

    TEST_ASSERT_FALSE(device_status_visible(status).sample.belt_stopped);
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
    RUN_TEST(test_visible_keeps_sample_when_connected);
    RUN_TEST(test_visible_hides_sample_when_down);
    RUN_TEST(test_visible_hides_sample_when_scanning);
    RUN_TEST(test_visible_hides_sample_when_listening);
    RUN_TEST(test_visible_keeps_connections);
    RUN_TEST(test_visible_zeroes_speed_when_belt_stopped);
    RUN_TEST(test_visible_hides_belt_stopped_when_down);
    return UNITY_END();
}
