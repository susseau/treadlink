// Collecting the device state: FTMS client state to treadmill link, and the sample it lets through.
// setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_device_status_reader
#include <unity.h>
#include "cmd_queue.h"
#include "device_status.h"
#include "ftms_cp.h"
#include "ftms_parse.h"
#include "treadmill_telemetry.h"
#include "wifi_policy.h"

// The reader calls the ESP services, which the fakes below stand in for
#include "../../components/device_status/device_status_reader.c"

#define STATE_OUTSIDE_ENUM ((ftms_state_t)99)

static ftms_state_t s_ftms_state;
static bool s_garmin_connected;
static wifi_state_t s_wifi_state;
static ftms_cp_status_t s_control;

ftms_state_t ftms_client_get_state(void)
{
    return s_ftms_state;
}

bool rsc_server_is_connected(void)
{
    return s_garmin_connected;
}

wifi_state_t wifi_manager_state(void)
{
    return s_wifi_state;
}

ftms_cp_status_t ftms_cmd_control_status(void)
{
    return s_control;
}

telemetry_sample_t telemetry_service_last_sample(void)
{
    return (telemetry_sample_t){.speed_kmh = 8.0f, .distance_m = 1200};
}

void setUp(void)
{
    s_ftms_state = FTMS_STATE_IDLE;
    s_garmin_connected = false;
    s_wifi_state = WIFI_STATE_CONNECTED;
    s_control = (ftms_cp_status_t){0};
}

void tearDown(void) {}

static device_status_t read_in_state(ftms_state_t state)
{
    s_ftms_state = state;
    return device_status_read();
}

static void test_idle_is_down(void)
{
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_DOWN, read_in_state(FTMS_STATE_IDLE).treadmill);
}

static void test_state_outside_enum_is_down(void)
{
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_DOWN, read_in_state(STATE_OUTSIDE_ENUM).treadmill);
}

static void test_scanning_is_scanning(void)
{
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_SCANNING, read_in_state(FTMS_STATE_SCANNING).treadmill);
}

static void test_reconnecting_is_listening(void)
{
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_LISTENING, read_in_state(FTMS_STATE_RECONNECTING).treadmill);
}

static void test_open_link_is_connected(void)
{
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_CONNECTED, read_in_state(FTMS_STATE_DISCOVERING).treadmill);
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_CONNECTED, read_in_state(FTMS_STATE_SUBSCRIBING).treadmill);
    TEST_ASSERT_EQUAL_INT(TREADMILL_LINK_CONNECTED, read_in_state(FTMS_STATE_STREAMING).treadmill);
}

static void test_streaming_keeps_sample(void)
{
    telemetry_sample_t sample = read_in_state(FTMS_STATE_STREAMING).sample;

    TEST_ASSERT_EQUAL_FLOAT(8.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(1200, sample.distance_m);
}

static void test_reconnecting_clears_sample(void)
{
    telemetry_sample_t sample = read_in_state(FTMS_STATE_RECONNECTING).sample;

    TEST_ASSERT_EQUAL_FLOAT(0.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(0, sample.distance_m);
}

static void test_other_services_are_passed_on(void)
{
    s_garmin_connected = true;
    s_wifi_state = WIFI_STATE_AP_FALLBACK;
    s_control = (ftms_cp_status_t){.control = FTMS_CP_DENIED, .retry_in_ms = 2000};

    device_status_t status = device_status_read();

    TEST_ASSERT_TRUE(status.garmin_connected);
    TEST_ASSERT_EQUAL_INT(WIFI_STATE_AP_FALLBACK, status.wifi);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_DENIED, status.control.control);
    TEST_ASSERT_EQUAL_UINT32(2000, status.control.retry_in_ms);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_idle_is_down);
    RUN_TEST(test_state_outside_enum_is_down);
    RUN_TEST(test_scanning_is_scanning);
    RUN_TEST(test_reconnecting_is_listening);
    RUN_TEST(test_open_link_is_connected);
    RUN_TEST(test_streaming_keeps_sample);
    RUN_TEST(test_reconnecting_clears_sample);
    RUN_TEST(test_other_services_are_passed_on);
    return UNITY_END();
}
