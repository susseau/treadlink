#include <unity.h>
#include "treadmill_telemetry.h"

#define FLOAT_TOLERANCE 0.01f

static const telemetry_config_t KMH_CONFIG = {
    .speed_is_mph = false,
    .cadence_factor = 1.4f,
    .cadence_offset = 120.0f,
};

static treadmill_telemetry_t s_telemetry;

void setUp(void)
{
    telemetry_init(&s_telemetry, &KMH_CONFIG);
}

void tearDown(void) {}

static ftms_treadmill_data_t ftms_at_speed(uint16_t speed_001kmh)
{
    ftms_treadmill_data_t ftms = {0};
    ftms.speed_001kmh = speed_001kmh;
    return ftms;
}

static telemetry_sample_t update_at_speed(uint16_t speed_001kmh, uint32_t now_ms)
{
    ftms_treadmill_data_t ftms = ftms_at_speed(speed_001kmh);
    return telemetry_update(&s_telemetry, &ftms, now_ms);
}

static ftms_treadmill_data_t ftms_with_optional_fields(bool present)
{
    ftms_treadmill_data_t ftms = ftms_at_speed(1000);
    ftms.incline_01pct = 25;
    ftms.hr_bpm = 72;
    ftms.elapsed_s = 30;
    ftms.has_incline = present;
    ftms.has_hr = present;
    ftms.has_elapsed = present;
    return ftms;
}

static void test_config_from_copies_telemetry_fields(void)
{
    treadlink_config_t config = {0};
    config.cadence_factor = 1.5f;
    config.cadence_offset = 115.0f;
    config.speed_is_mph = true;

    telemetry_config_t telemetry_config = telemetry_config_from(&config);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.5f, telemetry_config.cadence_factor);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 115.0f, telemetry_config.cadence_offset);
    TEST_ASSERT_TRUE(telemetry_config.speed_is_mph);
}

static void test_speed_in_kmh_mode(void)
{
    telemetry_sample_t sample = update_at_speed(1000, 1000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 10.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT16(711, sample.rsc.speed_256ths_mps);
}

static void test_speed_in_mph_mode(void)
{
    telemetry_config_t mph_config = KMH_CONFIG;
    mph_config.speed_is_mph = true;
    telemetry_init(&s_telemetry, &mph_config);

    telemetry_sample_t sample = update_at_speed(500, 1000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.0467f, sample.speed_kmh);
}

static void test_cadence_from_speed(void)
{
    telemetry_sample_t sample = update_at_speed(1000, 1000);

    TEST_ASSERT_EQUAL_UINT8(134, sample.rsc.cadence_spm);
}

static void test_cadence_zero_when_stopped(void)
{
    telemetry_sample_t sample = update_at_speed(0, 1000);

    TEST_ASSERT_EQUAL_UINT8(0, sample.rsc.cadence_spm);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 0.0f, sample.speed_kmh);
}

static void test_cadence_capped_at_254(void)
{
    telemetry_config_t steep_config = KMH_CONFIG;
    steep_config.cadence_factor = 30.0f;
    steep_config.cadence_offset = 0.0f;
    telemetry_init(&s_telemetry, &steep_config);

    telemetry_sample_t sample = update_at_speed(1000, 1000);

    TEST_ASSERT_EQUAL_UINT8(254, sample.rsc.cadence_spm);
}

static void test_running_above_6_kmh(void)
{
    TEST_ASSERT_FALSE(update_at_speed(600, 1000).rsc.is_running);
    TEST_ASSERT_TRUE(update_at_speed(601, 2000).rsc.is_running);
}

static void test_optional_fields_zero_when_absent(void)
{
    ftms_treadmill_data_t ftms = ftms_with_optional_fields(false);

    telemetry_sample_t sample = telemetry_update(&s_telemetry, &ftms, 1000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 0.0f, sample.incline_pct);
    TEST_ASSERT_EQUAL_UINT8(0, sample.hr_bpm);
    TEST_ASSERT_EQUAL_UINT16(0, sample.elapsed_s);
}

static void test_optional_fields_copied_when_present(void)
{
    ftms_treadmill_data_t ftms = ftms_with_optional_fields(true);

    telemetry_sample_t sample = telemetry_update(&s_telemetry, &ftms, 1000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 2.5f, sample.incline_pct);
    TEST_ASSERT_EQUAL_UINT8(72, sample.hr_bpm);
    TEST_ASSERT_EQUAL_UINT16(30, sample.elapsed_s);
}

static void test_distance_from_odometer(void)
{
    ftms_treadmill_data_t ftms = ftms_at_speed(1000);
    ftms.has_distance = true;
    ftms.total_distance_m = 1234;

    telemetry_sample_t sample = telemetry_update(&s_telemetry, &ftms, 1000);

    TEST_ASSERT_EQUAL_UINT32(1234, sample.distance_m);
    TEST_ASSERT_EQUAL_UINT32(12340, sample.rsc.total_distance_dm);
}

// 3.6 km/h is 1 m/s, so one second adds 10 dm
static void test_distance_integrated_without_odometer(void)
{
    update_at_speed(360, 1000);
    telemetry_sample_t sample = update_at_speed(360, 2000);

    TEST_ASSERT_EQUAL_UINT32(10, sample.rsc.total_distance_dm);
    TEST_ASSERT_EQUAL_UINT32(1, sample.distance_m);
}

static void test_integration_skips_gap_of_5_s(void)
{
    update_at_speed(360, 1000);
    telemetry_sample_t sample = update_at_speed(360, 7000);

    TEST_ASSERT_EQUAL_UINT32(0, sample.rsc.total_distance_dm);
}

// The pause at 0 km/h between 2000 and 3000 does not count towards the distance
static void test_integration_restarts_after_stop(void)
{
    update_at_speed(360, 1000);
    update_at_speed(0, 2000);
    update_at_speed(360, 3000);
    telemetry_sample_t sample = update_at_speed(360, 4000);

    TEST_ASSERT_EQUAL_UINT32(10, sample.rsc.total_distance_dm);
}

static void test_set_config_switches_to_mph(void)
{
    telemetry_config_t mph_config = KMH_CONFIG;
    mph_config.speed_is_mph = true;
    telemetry_set_config(&s_telemetry, &mph_config);

    telemetry_sample_t sample = update_at_speed(500, 1000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.0467f, sample.speed_kmh);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_config_from_copies_telemetry_fields);
    RUN_TEST(test_speed_in_kmh_mode);
    RUN_TEST(test_speed_in_mph_mode);
    RUN_TEST(test_cadence_from_speed);
    RUN_TEST(test_cadence_zero_when_stopped);
    RUN_TEST(test_cadence_capped_at_254);
    RUN_TEST(test_running_above_6_kmh);
    RUN_TEST(test_optional_fields_zero_when_absent);
    RUN_TEST(test_optional_fields_copied_when_present);
    RUN_TEST(test_distance_from_odometer);
    RUN_TEST(test_distance_integrated_without_odometer);
    RUN_TEST(test_integration_skips_gap_of_5_s);
    RUN_TEST(test_integration_restarts_after_stop);
    RUN_TEST(test_set_config_switches_to_mph);
    return UNITY_END();
}
