// Encoding of the RSC Measurement frame; pure function, nothing to clean up.
// Run: pio test -e native -f test_rsc_measurement
#include <unity.h>
#include "rsc_measurement.h"

void setUp(void) {}
void tearDown(void) {}

void test_running_frame(void)
{
    const rsc_data_t data = {
        .speed_256ths_mps = 711,
        .cadence_spm = 134,
        .total_distance_dm = 12340,
        .is_running = true,
    };
    const uint8_t expected[] = {0x06, 0xC7, 0x02, 0x43, 0x34, 0x30, 0x00, 0x00};
    uint8_t out[RSC_MEASUREMENT_MAX_LEN];

    size_t len = rsc_measurement_encode(&data, out);

    TEST_ASSERT_EQUAL_UINT(8, len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, out, 8);
}

void test_walking_frame_clears_running_flag(void)
{
    const rsc_data_t data = {
        .speed_256ths_mps = 711,
        .cadence_spm = 134,
        .total_distance_dm = 12340,
        .is_running = false,
    };
    uint8_t out[RSC_MEASUREMENT_MAX_LEN];

    rsc_measurement_encode(&data, out);

    TEST_ASSERT_EQUAL_HEX8(0x02, out[0]);
}

void test_cadence_sent_as_half_rounded_up(void)
{
    const rsc_data_t data = { .cadence_spm = 149 };
    uint8_t out[RSC_MEASUREMENT_MAX_LEN];

    rsc_measurement_encode(&data, out);

    TEST_ASSERT_EQUAL_UINT8(75, out[3]);
}

void test_distance_little_endian(void)
{
    const rsc_data_t data = { .total_distance_dm = 0x01020304 };
    const uint8_t expected[] = {0x04, 0x03, 0x02, 0x01};
    uint8_t out[RSC_MEASUREMENT_MAX_LEN];

    rsc_measurement_encode(&data, out);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, &out[4], 4);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_running_frame);
    RUN_TEST(test_walking_frame_clears_running_flag);
    RUN_TEST(test_cadence_sent_as_half_rounded_up);
    RUN_TEST(test_distance_little_endian);
    return UNITY_END();
}
