// FTMS parsing: Treadmill Data packets, Supported Speed Range, descriptor ranges, notification routing; no state to clean up.
// Run: pio test -e native -f test_ftms_parse
#include <unity.h>
#include "ftms_parse.h"

// KA-1: flags 0x259e, speed 1.60 km/h, distance 10 m, HR 69, elapsed 23 s
static const uint8_t RUNR_PACKET[29] = {
    0x9e, 0x25, 0xa0, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x45, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00,
};

void setUp(void) {}
void tearDown(void) {}

static void test_runr_packet_gives_speed_distance_hr_and_elapsed(void)
{
    ftms_treadmill_data_t td;

    TEST_ASSERT_TRUE(ftms_parse_treadmill_data(RUNR_PACKET, sizeof(RUNR_PACKET), &td));
    TEST_ASSERT_EQUAL_UINT16(160, td.speed_001kmh);
    TEST_ASSERT_EQUAL_UINT32(10, td.total_distance_m);
    TEST_ASSERT_EQUAL_UINT8(69, td.hr_bpm);
    TEST_ASSERT_EQUAL_UINT16(23, td.elapsed_s);
    TEST_ASSERT_TRUE(td.has_distance);
    TEST_ASSERT_TRUE(td.has_hr);
    TEST_ASSERT_TRUE(td.has_elapsed);
}

static void test_speed_only_packet_has_no_optional_fields(void)
{
    const uint8_t packet[] = {0x00, 0x00, 0x2c, 0x01};
    ftms_treadmill_data_t td;

    TEST_ASSERT_TRUE(ftms_parse_treadmill_data(packet, sizeof(packet), &td));
    TEST_ASSERT_TRUE(td.has_speed);
    TEST_ASSERT_EQUAL_UINT16(300, td.speed_001kmh);
    TEST_ASSERT_FALSE(td.has_incline);
    TEST_ASSERT_FALSE(td.has_distance);
    TEST_ASSERT_FALSE(td.has_hr);
    TEST_ASSERT_FALSE(td.has_elapsed);
    TEST_ASSERT_EQUAL_UINT8(0, td.hr_bpm);
}

static void test_metabolic_equivalent_is_skipped_before_elapsed(void)
{
    const uint8_t packet[] = {0x00, 0x07, 0x64, 0x00, 0x50, 0x0a, 0x2c, 0x01};
    ftms_treadmill_data_t td;

    ftms_parse_treadmill_data(packet, sizeof(packet), &td);

    TEST_ASSERT_EQUAL_UINT16(100, td.speed_001kmh);
    TEST_ASSERT_EQUAL_UINT8(80, td.hr_bpm);
    TEST_ASSERT_EQUAL_UINT16(300, td.elapsed_s);
}

static void test_field_cut_by_packet_end_is_absent(void)
{
    ftms_treadmill_data_t td;

    TEST_ASSERT_TRUE(ftms_parse_treadmill_data(RUNR_PACKET, 23, &td));
    TEST_ASSERT_EQUAL_UINT8(69, td.hr_bpm);
    TEST_ASSERT_TRUE(td.has_hr);
    TEST_ASSERT_FALSE(td.has_elapsed);
    TEST_ASSERT_EQUAL_UINT32(10, td.total_distance_m);
}

static void test_more_data_packet_has_no_speed_and_keeps_other_fields(void)
{
    // More Data + Total Distance + Heart Rate: 1000 m, 80 bpm
    const uint8_t packet[] = {0x05, 0x01, 0xe8, 0x03, 0x00, 0x50};
    ftms_treadmill_data_t td;

    TEST_ASSERT_TRUE(ftms_parse_treadmill_data(packet, sizeof(packet), &td));
    TEST_ASSERT_FALSE(td.has_speed);
    TEST_ASSERT_EQUAL_UINT16(0, td.speed_001kmh);
    TEST_ASSERT_TRUE(td.has_distance);
    TEST_ASSERT_EQUAL_UINT32(1000, td.total_distance_m);
    TEST_ASSERT_TRUE(td.has_hr);
    TEST_ASSERT_EQUAL_UINT8(80, td.hr_bpm);
}

static void test_more_data_packet_shorter_than_four_bytes_is_accepted(void)
{
    const uint8_t packet[] = {0x01, 0x01, 0x50};
    ftms_treadmill_data_t td;

    TEST_ASSERT_TRUE(ftms_parse_treadmill_data(packet, sizeof(packet), &td));
    TEST_ASSERT_FALSE(td.has_speed);
    TEST_ASSERT_EQUAL_UINT8(80, td.hr_bpm);
}

static void test_packet_without_complete_flags_is_rejected(void)
{
    const uint8_t packet[] = {0x01};
    ftms_treadmill_data_t td;

    TEST_ASSERT_FALSE(ftms_parse_treadmill_data(packet, sizeof(packet), &td));
}

static void test_speed_packet_shorter_than_four_bytes_is_rejected(void)
{
    const uint8_t packet[] = {0x00, 0x00, 0x2c};
    ftms_treadmill_data_t td;

    TEST_ASSERT_FALSE(ftms_parse_treadmill_data(packet, sizeof(packet), &td));
}

// Runr-S after the self-test: minimum 0, maximum 16.00 km/h, increment 0
static void test_speed_range_max_after_self_test(void)
{
    const uint8_t range[] = {0x00, 0x00, 0x40, 0x06, 0x00, 0x00};
    uint16_t max_units = 0xFFFF;

    TEST_ASSERT_TRUE(ftms_parse_speed_range_max(range, sizeof(range), &max_units));
    TEST_ASSERT_EQUAL_UINT16(1600, max_units);
}

static void test_speed_range_max_zero_in_self_test(void)
{
    const uint8_t range[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint16_t max_units = 0xFFFF;

    TEST_ASSERT_TRUE(ftms_parse_speed_range_max(range, sizeof(range), &max_units));
    TEST_ASSERT_EQUAL_UINT16(0, max_units);
}

static void test_speed_range_too_short(void)
{
    const uint8_t range[] = {0x00, 0x00, 0x40};
    uint16_t max_units = 0;

    TEST_ASSERT_FALSE(ftms_parse_speed_range_max(range, sizeof(range), &max_units));
}

static void assert_range(uint16_t start, uint16_t end, ftms_handle_range_t range)
{
    TEST_ASSERT_EQUAL_UINT16(start, range.start);
    TEST_ASSERT_EQUAL_UINT16(end, range.end);
}

static void test_dsc_range_ends_before_next_declaration(void)
{
    ftms_handle_range_t range = {10, 0};

    ftms_dsc_range_on_decl(&range, 19);

    assert_range(10, 18, range);
}

static void test_dsc_range_last_chr_ends_at_service_end(void)
{
    ftms_handle_range_t range = {20, 0};

    ftms_dsc_range_finish(&range, 30);

    assert_range(20, 30, range);
}

static void test_dsc_range_control_point_before_data(void)
{
    ftms_handle_range_t control_point = {10, 0};

    ftms_dsc_range_on_decl(&control_point, 19);
    ftms_handle_range_t treadmill_data = {20, 0};
    ftms_dsc_range_finish(&control_point, 30);
    ftms_dsc_range_finish(&treadmill_data, 30);

    assert_range(10, 18, control_point);
    assert_range(20, 30, treadmill_data);
}

static void test_dsc_range_skips_foreign_chr_between(void)
{
    ftms_handle_range_t range = {10, 0};

    ftms_dsc_range_on_decl(&range, 14);
    ftms_dsc_range_on_decl(&range, 19);

    assert_range(10, 13, range);
}

static void test_dsc_range_non_adjacent_handles(void)
{
    ftms_handle_range_t range = {41, 0};

    ftms_dsc_range_on_decl(&range, 57);

    assert_range(41, 56, range);
}

static void test_dsc_range_single_descriptor_after_value(void)
{
    ftms_handle_range_t range = {10, 0};

    ftms_dsc_range_on_decl(&range, 12);

    assert_range(10, 11, range);
}

static void test_dsc_range_empty_without_descriptors(void)
{
    ftms_handle_range_t range = {10, 0};

    ftms_dsc_range_on_decl(&range, 11);

    assert_range(10, 10, range);
}

static void test_dsc_range_many_characteristics(void)
{
    ftms_handle_range_t range = {10, 0};

    for (uint16_t def_handle = 12; def_handle <= 100; def_handle += 2) {
        ftms_dsc_range_on_decl(&range, def_handle);
    }
    ftms_dsc_range_finish(&range, 120);

    assert_range(10, 11, range);
}

static void test_dsc_range_not_found_stays_empty(void)
{
    ftms_handle_range_t range = {0, 0};

    ftms_dsc_range_on_decl(&range, 9);
    ftms_dsc_range_finish(&range, 30);

    assert_range(0, 0, range);
}

static void test_notify_from_treadmill_data_handle_goes_to_parser(void)
{
    TEST_ASSERT_EQUAL(FTMS_NOTIFY_TREADMILL_DATA,
                      ftms_notify_route(0x0010, 0x0010, 0x0016));
}

static void test_notify_from_control_point_handle_goes_to_control_point(void)
{
    TEST_ASSERT_EQUAL(FTMS_NOTIFY_CONTROL_POINT,
                      ftms_notify_route(0x0016, 0x0010, 0x0016));
}

static void test_notify_from_foreign_handle_is_unknown(void)
{
    TEST_ASSERT_EQUAL(FTMS_NOTIFY_UNKNOWN,
                      ftms_notify_route(0x0020, 0x0010, 0x0016));
}

static void test_notify_from_handle_zero_after_reset_is_unknown(void)
{
    TEST_ASSERT_EQUAL(FTMS_NOTIFY_UNKNOWN, ftms_notify_route(0, 0, 0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_runr_packet_gives_speed_distance_hr_and_elapsed);
    RUN_TEST(test_speed_only_packet_has_no_optional_fields);
    RUN_TEST(test_metabolic_equivalent_is_skipped_before_elapsed);
    RUN_TEST(test_field_cut_by_packet_end_is_absent);
    RUN_TEST(test_more_data_packet_has_no_speed_and_keeps_other_fields);
    RUN_TEST(test_more_data_packet_shorter_than_four_bytes_is_accepted);
    RUN_TEST(test_packet_without_complete_flags_is_rejected);
    RUN_TEST(test_speed_packet_shorter_than_four_bytes_is_rejected);
    RUN_TEST(test_speed_range_max_after_self_test);
    RUN_TEST(test_speed_range_max_zero_in_self_test);
    RUN_TEST(test_speed_range_too_short);
    RUN_TEST(test_dsc_range_ends_before_next_declaration);
    RUN_TEST(test_dsc_range_last_chr_ends_at_service_end);
    RUN_TEST(test_dsc_range_control_point_before_data);
    RUN_TEST(test_dsc_range_skips_foreign_chr_between);
    RUN_TEST(test_dsc_range_non_adjacent_handles);
    RUN_TEST(test_dsc_range_single_descriptor_after_value);
    RUN_TEST(test_dsc_range_empty_without_descriptors);
    RUN_TEST(test_dsc_range_many_characteristics);
    RUN_TEST(test_dsc_range_not_found_stays_empty);
    RUN_TEST(test_notify_from_treadmill_data_handle_goes_to_parser);
    RUN_TEST(test_notify_from_control_point_handle_goes_to_control_point);
    RUN_TEST(test_notify_from_foreign_handle_is_unknown);
    RUN_TEST(test_notify_from_handle_zero_after_reset_is_unknown);
    return UNITY_END();
}
