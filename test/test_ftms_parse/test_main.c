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

static void test_packet_shorter_than_four_bytes_is_rejected(void)
{
    const uint8_t packet[] = {0x00, 0x00, 0x2c};
    ftms_treadmill_data_t td;

    TEST_ASSERT_FALSE(ftms_parse_treadmill_data(packet, sizeof(packet), &td));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_runr_packet_gives_speed_distance_hr_and_elapsed);
    RUN_TEST(test_speed_only_packet_has_no_optional_fields);
    RUN_TEST(test_metabolic_equivalent_is_skipped_before_elapsed);
    RUN_TEST(test_field_cut_by_packet_end_is_absent);
    RUN_TEST(test_packet_shorter_than_four_bytes_is_rejected);
    return UNITY_END();
}
