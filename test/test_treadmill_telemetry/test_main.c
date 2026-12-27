// Treadmill telemetry: speed, cadence, distance and belt stop; setUp resets it, nothing else to clean up.
// Run: pio test -e native -f test_treadmill_telemetry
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

static telemetry_sample_t update_with_odometer(uint32_t total_distance_m, uint16_t speed_001kmh,
                                               uint32_t now_ms)
{
    ftms_treadmill_data_t ftms = ftms_at_speed(speed_001kmh);
    ftms.has_distance = true;
    ftms.total_distance_m = total_distance_m;
    return telemetry_update(&s_telemetry, &ftms, now_ms);
}

static telemetry_sample_t simulate_at_speed(uint16_t speed_001kmh, uint32_t now_ms)
{
    ftms_treadmill_data_t ftms = ftms_at_speed(speed_001kmh);
    return telemetry_simulate(&s_telemetry, &ftms, now_ms);
}

static ftms_treadmill_data_t ftms_with_elapsed(uint16_t speed_001kmh, uint16_t elapsed_s)
{
    ftms_treadmill_data_t ftms = ftms_at_speed(speed_001kmh);
    ftms.has_elapsed = true;
    ftms.elapsed_s = elapsed_s;
    return ftms;
}

static telemetry_sample_t update_with_elapsed(uint16_t speed_001kmh, uint16_t elapsed_s,
                                              uint32_t now_ms)
{
    ftms_treadmill_data_t ftms = ftms_with_elapsed(speed_001kmh, elapsed_s);
    return telemetry_update(&s_telemetry, &ftms, now_ms);
}

// Packets every 100 ms at 3 km/h with elapsed_s stuck at 10; returns the sample from until_ms
static telemetry_sample_t stall_elapsed_until(uint32_t until_ms)
{
    telemetry_sample_t sample = {0};
    for (uint32_t now_ms = 0; now_ms <= until_ms; now_ms += 100) {
        sample = update_with_elapsed(300, 10, now_ms);
    }
    return sample;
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

// 400 intervals of 250 ms at 1 m/s give 100 m; each step adds 2.5 dm
static void test_integration_keeps_fraction_of_decimetre(void)
{
    telemetry_sample_t sample = {0};
    for (uint32_t i = 0; i < 401; i++) {
        sample = update_at_speed(360, 1000 + i * 250);
    }

    TEST_ASSERT_UINT32_WITHIN(1, 1000, sample.rsc.total_distance_dm);
}

// The treadmill odometer dropping from 520 to 3 is a treadmill reset, not a shorter run
static void test_odometer_reset_keeps_distance_growing(void)
{
    TEST_ASSERT_EQUAL_UINT32(500, update_with_odometer(500, 0, 1000).distance_m);
    TEST_ASSERT_EQUAL_UINT32(520, update_with_odometer(520, 0, 2000).distance_m);
    TEST_ASSERT_EQUAL_UINT32(523, update_with_odometer(3, 0, 3000).distance_m);
    TEST_ASSERT_EQUAL_UINT32(530, update_with_odometer(10, 0, 4000).distance_m);
}

// A zero odometer means no reading: 1 s at 1 m/s is integrated, the next reading does not lower it
static void test_zero_odometer_falls_back_to_integration(void)
{
    update_with_odometer(520, 0, 1000);
    update_with_odometer(0, 360, 2000);
    update_with_odometer(0, 360, 3000);
    telemetry_sample_t sample = update_with_odometer(3, 0, 4000);

    TEST_ASSERT_EQUAL_UINT32(521, sample.distance_m);
}

// Time already covered by the odometer (1000-4000 ms) is not integrated again after it drops to zero
static void test_odometer_time_not_integrated_again(void)
{
    update_at_speed(360, 1000);
    update_with_odometer(100, 360, 2000);
    update_with_odometer(101, 360, 3000);
    telemetry_sample_t sample = update_with_odometer(0, 360, 4000);

    TEST_ASSERT_EQUAL_UINT32(101, sample.distance_m);
    TEST_ASSERT_EQUAL_UINT32(1010, sample.rsc.total_distance_dm);
    TEST_ASSERT_EQUAL_UINT32(1020, update_with_odometer(0, 360, 5000).rsc.total_distance_dm);
}

static void test_distance_never_decreases(void)
{
    const uint32_t odometer_m[] = {100, 150, 0, 20, 40};
    uint32_t previous_dm = 0;
    telemetry_sample_t sample = {0};

    for (uint32_t i = 0; i < sizeof(odometer_m) / sizeof(odometer_m[0]); i++) {
        sample = update_with_odometer(odometer_m[i], 0, 1000 + i * 1000);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(previous_dm, sample.rsc.total_distance_dm);
        previous_dm = sample.rsc.total_distance_dm;
    }

    TEST_ASSERT_EQUAL_UINT32(1700, sample.rsc.total_distance_dm);
}

static void test_reset_distance_starts_from_zero(void)
{
    update_with_odometer(500, 0, 1000);
    telemetry_reset_distance(&s_telemetry);
    TEST_ASSERT_EQUAL_UINT32(1500, update_with_odometer(1500, 0, 2000).distance_m);

    telemetry_reset_distance(&s_telemetry);
    TEST_ASSERT_EQUAL_UINT32(0, update_at_speed(0, 3000).distance_m);
}

static void test_reset_distance_restarts_integration(void)
{
    update_at_speed(360, 1000);
    telemetry_reset_distance(&s_telemetry);

    TEST_ASSERT_EQUAL_UINT32(0, update_at_speed(360, 2000).rsc.total_distance_dm);
    TEST_ASSERT_EQUAL_UINT32(10, update_at_speed(360, 3000).rsc.total_distance_dm);
}

static void test_set_config_switches_to_mph(void)
{
    telemetry_config_t mph_config = KMH_CONFIG;
    mph_config.speed_is_mph = true;
    telemetry_set_config(&s_telemetry, &mph_config);

    telemetry_sample_t sample = update_at_speed(500, 1000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.0467f, sample.speed_kmh);
}

// KA-4: 11 km/h on a mph treadmill is 6.84 mph
static void test_units_in_mph_mode(void)
{
    TEST_ASSERT_EQUAL_UINT16(684, telemetry_kmh_to_treadmill_units(11.0f, true));
}

static void test_units_in_kmh_mode(void)
{
    TEST_ASSERT_EQUAL_UINT16(1100, telemetry_kmh_to_treadmill_units(11.0f, false));
}

static void test_units_round_to_nearest(void)
{
    TEST_ASSERT_EQUAL_UINT16(99, telemetry_kmh_to_treadmill_units(1.6f, true));
}

static void test_units_negative_gives_zero(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, telemetry_kmh_to_treadmill_units(-1.0f, false));
}

static void test_units_saturate_at_max(void)
{
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, telemetry_kmh_to_treadmill_units(1000.0f, false));
}

static void test_simulated_kmh_round_trips_in_mph_mode(void)
{
    telemetry_config_t mph_config = KMH_CONFIG;
    mph_config.speed_is_mph = true;
    telemetry_init(&s_telemetry, &mph_config);

    // 8 km/h / 1.60934 = 4.971 mph, computed by hand
    telemetry_sample_t sample = update_at_speed(497, 1000);

    TEST_ASSERT_FLOAT_WITHIN(0.02f, 8.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT16(497, telemetry_kmh_to_treadmill_units(8.0f, true));
}

static void test_last_sample_zero_before_first_packet(void)
{
    telemetry_sample_t sample = telemetry_last_sample(&s_telemetry);

    TEST_ASSERT_EQUAL_FLOAT(0.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(0, sample.distance_m);
    TEST_ASSERT_EQUAL_UINT8(0, sample.hr_bpm);
}

static void test_last_sample_is_latest_update(void)
{
    update_at_speed(1000, 1000);
    update_at_speed(500, 2000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 5.0f, telemetry_last_sample(&s_telemetry).speed_kmh);
}

static void test_forget_sample_clears_measurements(void)
{
    update_with_odometer(100, 1000, 1000);
    telemetry_forget_sample(&s_telemetry);

    telemetry_sample_t sample = telemetry_last_sample(&s_telemetry);

    TEST_ASSERT_EQUAL_FLOAT(0.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(0, sample.distance_m);
    TEST_ASSERT_EQUAL_UINT8(0, sample.rsc.cadence_spm);
    TEST_ASSERT_EQUAL_UINT16(0, sample.rsc.speed_256ths_mps);
    TEST_ASSERT_EQUAL_UINT32(0, sample.rsc.total_distance_dm);
    TEST_ASSERT_FALSE(sample.rsc.is_running);
}

// The odometer dropping from 100 to 20 is a treadmill reset, so 20 m is added
static void test_forget_sample_keeps_odometer_distance(void)
{
    update_with_odometer(100, 0, 1000);
    telemetry_forget_sample(&s_telemetry);

    TEST_ASSERT_EQUAL_UINT32(120, update_with_odometer(20, 0, 2000).distance_m);
}

// 10.8 km/h is 3 m/s, so one second adds 3 m
static void test_forget_sample_keeps_integration(void)
{
    update_at_speed(1080, 0);
    telemetry_forget_sample(&s_telemetry);

    TEST_ASSERT_EQUAL_UINT32(3, update_at_speed(1080, 1000).distance_m);
}

// Disconnect, simulation, reconnect: the panel must not show the simulated speed
static void test_simulation_hidden_until_first_packet(void)
{
    update_at_speed(1000, 1000);
    telemetry_forget_sample(&s_telemetry);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.0f, simulate_at_speed(800, 2000).speed_kmh);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, telemetry_last_sample(&s_telemetry).speed_kmh);

    update_at_speed(400, 3000);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 4.0f, telemetry_last_sample(&s_telemetry).speed_kmh);
}

static void test_simulation_hidden_after_init(void)
{
    simulate_at_speed(800, 1000);

    TEST_ASSERT_EQUAL_FLOAT(0.0f, telemetry_last_sample(&s_telemetry).speed_kmh);
}

// 10.8 km/h is 3 m/s, so each second adds 3 m
static void test_simulation_adds_distance_without_treadmill(void)
{
    simulate_at_speed(1080, 0);
    TEST_ASSERT_EQUAL_UINT32(30, simulate_at_speed(1080, 1000).rsc.total_distance_dm);

    telemetry_sample_t hidden = telemetry_last_sample(&s_telemetry);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, hidden.speed_kmh);
    TEST_ASSERT_EQUAL_UINT32(0, hidden.distance_m);
}

// Run, disconnect, simulation, reconnect; 10.8 km/h is 3 m/s, so each second adds 3 m
static void test_simulated_distance_left_out_after_reconnect(void)
{
    update_with_odometer(100, 1080, 1000);
    telemetry_forget_sample(&s_telemetry);
    simulate_at_speed(1080, 2000);
    TEST_ASSERT_EQUAL_UINT32(1030, simulate_at_speed(1080, 3000).rsc.total_distance_dm);

    TEST_ASSERT_EQUAL_UINT32(1000, update_at_speed(1080, 4000).rsc.total_distance_dm);
}

// The gap from 0 to 2 s belongs to the treadmill, whatever was simulated inside it
static void test_simulation_keeps_treadmill_integration(void)
{
    update_at_speed(1080, 0);
    simulate_at_speed(0, 1000);

    TEST_ASSERT_EQUAL_UINT32(60, update_at_speed(1080, 2000).rsc.total_distance_dm);
}

static void test_simulated_distance_grows_between_treadmill_packets(void)
{
    simulate_at_speed(1080, 0);
    update_at_speed(0, 500);

    TEST_ASSERT_EQUAL_UINT32(30, simulate_at_speed(1080, 1000).rsc.total_distance_dm);
}

static void test_reset_distance_clears_simulated_distance(void)
{
    simulate_at_speed(1080, 0);
    simulate_at_speed(1080, 1000);
    telemetry_reset_distance(&s_telemetry);

    TEST_ASSERT_EQUAL_UINT32(0, simulate_at_speed(1080, 2000).rsc.total_distance_dm);
}

static void test_simulation_replaces_sample_after_packet(void)
{
    update_at_speed(1000, 1000);
    simulate_at_speed(800, 2000);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 8.0f, telemetry_last_sample(&s_telemetry).speed_kmh);
}

static void test_belt_not_stopped_while_elapsed_rises(void)
{
    TEST_ASSERT_FALSE(update_with_elapsed(300, 10, 0).belt_stopped);
    TEST_ASSERT_FALSE(update_with_elapsed(300, 11, 1000).belt_stopped);
    TEST_ASSERT_FALSE(update_with_elapsed(300, 12, 2000).belt_stopped);
    TEST_ASSERT_FALSE(update_with_elapsed(300, 13, 3000).belt_stopped);
    TEST_ASSERT_FALSE(update_with_elapsed(300, 14, 4000).belt_stopped);
}

static void test_belt_stopped_after_elapsed_stalls_3s(void)
{
    TEST_ASSERT_FALSE(stall_elapsed_until(2900).belt_stopped);
    TEST_ASSERT_TRUE(update_with_elapsed(300, 10, 3000).belt_stopped);
}

// The watch stream must not change; cadence is 3 * 1.4 + 120 = 124.2
static void test_belt_stopped_keeps_rsc_values(void)
{
    TEST_ASSERT_EQUAL_UINT8(124, stall_elapsed_until(0).rsc.cadence_spm);

    telemetry_sample_t sample = stall_elapsed_until(3000);

    TEST_ASSERT_TRUE(sample.belt_stopped);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 3.0f, sample.speed_kmh);
    TEST_ASSERT_EQUAL_UINT16(213, sample.rsc.speed_256ths_mps);
    TEST_ASSERT_FALSE(sample.rsc.is_running);
    TEST_ASSERT_EQUAL_UINT8(124, sample.rsc.cadence_spm);
}

// No odometer field: 2.9 s at 3 km/h before the stall is noticed add 24 dm, the stopped belt adds nothing
static void test_stopped_belt_adds_no_integrated_distance(void)
{
    TEST_ASSERT_EQUAL_UINT32(24, stall_elapsed_until(3000).rsc.total_distance_dm);

    telemetry_sample_t sample = {0};
    for (uint32_t now_ms = 3100; now_ms <= 6000; now_ms += 100) {
        sample = update_with_elapsed(300, 10, now_ms);
    }

    TEST_ASSERT_TRUE(sample.belt_stopped);
    TEST_ASSERT_EQUAL_UINT32(24, sample.rsc.total_distance_dm);
    TEST_ASSERT_EQUAL_UINT32(2, sample.distance_m);
}

// 3.6 km/h is 1 m/s, so one second after the restart adds 10 dm
static void test_integration_restarts_when_belt_runs_again(void)
{
    stall_elapsed_until(6000);
    update_with_elapsed(360, 11, 6100);

    telemetry_sample_t sample = update_with_elapsed(360, 12, 7100);

    TEST_ASSERT_FALSE(sample.belt_stopped);
    TEST_ASSERT_EQUAL_UINT32(34, sample.rsc.total_distance_dm);
}

// A packet without elapsed time is no proof that the belt runs again
static void test_packet_without_elapsed_adds_no_distance_to_stopped_belt(void)
{
    TEST_ASSERT_EQUAL_UINT32(24, stall_elapsed_until(3000).rsc.total_distance_dm);

    update_at_speed(300, 3100);
    telemetry_sample_t sample = update_at_speed(300, 4100);

    TEST_ASSERT_FALSE(sample.belt_stopped);
    TEST_ASSERT_EQUAL_UINT32(24, sample.rsc.total_distance_dm);
}

// 3.6 km/h is 1 m/s, so one second after elapsed time moves again adds 10 dm
static void test_elapsed_progress_after_packets_without_elapsed_restarts_integration(void)
{
    stall_elapsed_until(3000);
    update_at_speed(300, 3100);
    update_with_elapsed(360, 11, 3200);

    telemetry_sample_t sample = update_with_elapsed(360, 12, 4200);

    TEST_ASSERT_FALSE(sample.belt_stopped);
    TEST_ASSERT_EQUAL_UINT32(34, sample.rsc.total_distance_dm);
}

static void test_zero_speed_without_elapsed_clears_belt_stopped(void)
{
    stall_elapsed_until(3000);

    TEST_ASSERT_FALSE(update_at_speed(0, 3100).belt_stopped);
    TEST_ASSERT_FALSE(update_at_speed(300, 3200).belt_stopped);
}

// The stall is counted from the first moving packet, not from before the reported stop
static void test_zero_speed_without_elapsed_restarts_stall_tracking(void)
{
    stall_elapsed_until(3000);
    for (uint32_t now_ms = 4000; now_ms <= 8000; now_ms += 1000) {
        update_at_speed(0, now_ms);
    }

    TEST_ASSERT_FALSE(update_with_elapsed(300, 10, 8100).belt_stopped);
    TEST_ASSERT_TRUE(update_with_elapsed(300, 10, 11100).belt_stopped);
}

// The simulated speed is not the stalled treadmill's; 3.6 km/h for one second adds 10 dm
static void test_simulation_adds_distance_while_belt_stopped(void)
{
    TEST_ASSERT_EQUAL_UINT32(24, stall_elapsed_until(3000).rsc.total_distance_dm);
    simulate_at_speed(360, 3100);

    TEST_ASSERT_EQUAL_UINT32(34, simulate_at_speed(360, 4100).rsc.total_distance_dm);
}

static void test_belt_running_again_clears_stopped(void)
{
    TEST_ASSERT_TRUE(stall_elapsed_until(3000).belt_stopped);

    TEST_ASSERT_FALSE(update_with_elapsed(300, 11, 3100).belt_stopped);
}

static void test_zero_speed_is_not_belt_stopped(void)
{
    for (uint32_t now_ms = 0; now_ms <= 5000; now_ms += 1000) {
        TEST_ASSERT_FALSE(update_with_elapsed(0, 0, now_ms).belt_stopped);
    }
}

static void test_belt_start_counts_stall_from_first_moving_packet(void)
{
    for (uint32_t now_ms = 0; now_ms <= 8000; now_ms += 1000) {
        update_with_elapsed(0, 0, now_ms);
    }

    TEST_ASSERT_FALSE(update_with_elapsed(160, 0, 8100).belt_stopped);
    TEST_ASSERT_FALSE(update_with_elapsed(160, 0, 10000).belt_stopped);
}

static void test_no_elapsed_field_is_never_belt_stopped(void)
{
    for (uint32_t now_ms = 0; now_ms <= 5000; now_ms += 1000) {
        TEST_ASSERT_FALSE(update_at_speed(300, now_ms).belt_stopped);
    }
}

static void test_packet_without_elapsed_does_not_count_as_progress(void)
{
    update_with_elapsed(300, 10, 0);

    TEST_ASSERT_FALSE(update_at_speed(300, 1500).belt_stopped);
    TEST_ASSERT_TRUE(update_with_elapsed(300, 10, 3000).belt_stopped);
}

static void test_simulated_sample_is_never_belt_stopped(void)
{
    ftms_treadmill_data_t ftms = ftms_with_elapsed(300, 10);

    TEST_ASSERT_FALSE(telemetry_simulate(&s_telemetry, &ftms, 0).belt_stopped);
    TEST_ASSERT_FALSE(telemetry_simulate(&s_telemetry, &ftms, 5000).belt_stopped);
}

static void test_forget_sample_restarts_stall_tracking(void)
{
    TEST_ASSERT_TRUE(stall_elapsed_until(3000).belt_stopped);
    telemetry_forget_sample(&s_telemetry);

    TEST_ASSERT_FALSE(update_with_elapsed(300, 10, 4000).belt_stopped);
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
    RUN_TEST(test_integration_keeps_fraction_of_decimetre);
    RUN_TEST(test_odometer_reset_keeps_distance_growing);
    RUN_TEST(test_zero_odometer_falls_back_to_integration);
    RUN_TEST(test_odometer_time_not_integrated_again);
    RUN_TEST(test_distance_never_decreases);
    RUN_TEST(test_reset_distance_starts_from_zero);
    RUN_TEST(test_reset_distance_restarts_integration);
    RUN_TEST(test_set_config_switches_to_mph);
    RUN_TEST(test_units_in_mph_mode);
    RUN_TEST(test_units_in_kmh_mode);
    RUN_TEST(test_units_round_to_nearest);
    RUN_TEST(test_units_negative_gives_zero);
    RUN_TEST(test_units_saturate_at_max);
    RUN_TEST(test_simulated_kmh_round_trips_in_mph_mode);
    RUN_TEST(test_last_sample_zero_before_first_packet);
    RUN_TEST(test_last_sample_is_latest_update);
    RUN_TEST(test_forget_sample_clears_measurements);
    RUN_TEST(test_forget_sample_keeps_odometer_distance);
    RUN_TEST(test_forget_sample_keeps_integration);
    RUN_TEST(test_simulation_hidden_until_first_packet);
    RUN_TEST(test_simulation_hidden_after_init);
    RUN_TEST(test_simulation_adds_distance_without_treadmill);
    RUN_TEST(test_simulated_distance_left_out_after_reconnect);
    RUN_TEST(test_simulation_keeps_treadmill_integration);
    RUN_TEST(test_simulated_distance_grows_between_treadmill_packets);
    RUN_TEST(test_reset_distance_clears_simulated_distance);
    RUN_TEST(test_simulation_replaces_sample_after_packet);
    RUN_TEST(test_belt_not_stopped_while_elapsed_rises);
    RUN_TEST(test_belt_stopped_after_elapsed_stalls_3s);
    RUN_TEST(test_belt_stopped_keeps_rsc_values);
    RUN_TEST(test_stopped_belt_adds_no_integrated_distance);
    RUN_TEST(test_integration_restarts_when_belt_runs_again);
    RUN_TEST(test_packet_without_elapsed_adds_no_distance_to_stopped_belt);
    RUN_TEST(test_zero_speed_without_elapsed_restarts_stall_tracking);
    RUN_TEST(test_elapsed_progress_after_packets_without_elapsed_restarts_integration);
    RUN_TEST(test_zero_speed_without_elapsed_clears_belt_stopped);
    RUN_TEST(test_simulation_adds_distance_while_belt_stopped);
    RUN_TEST(test_belt_running_again_clears_stopped);
    RUN_TEST(test_zero_speed_is_not_belt_stopped);
    RUN_TEST(test_belt_start_counts_stall_from_first_moving_packet);
    RUN_TEST(test_no_elapsed_field_is_never_belt_stopped);
    RUN_TEST(test_packet_without_elapsed_does_not_count_as_progress);
    RUN_TEST(test_simulated_sample_is_never_belt_stopped);
    RUN_TEST(test_forget_sample_restarts_stall_tracking);
    return UNITY_END();
}
