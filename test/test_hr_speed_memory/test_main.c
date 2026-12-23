#include <stddef.h>
#include <stdint.h>
#include <unity.h>
#include "hr_speed_memory.h"

#define FLOAT_TOLERANCE 0.001f
// Entry of the 135-140 bpm slot: the version byte, then 27 slots of 4 bytes
#define ENTRY_HR_OFFSET 109
#define ENTRY_SPEED_OFFSET 111

void setUp(void) {}

void tearDown(void) {}

static void put(hr_speed_memory_t *memory, float hr_bpm, float speed_kmh)
{
    hr_speed_memory_put(memory, (speed_point_t){ .hr_bpm = hr_bpm, .speed_kmh = speed_kmh });
}

static void assert_found(const hr_speed_memory_t *memory, float center_bpm, float hr_bpm, float speed_kmh)
{
    speed_point_t point = { 0 };
    TEST_ASSERT_TRUE(hr_speed_memory_find(memory, center_bpm, &point));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, hr_bpm, point.hr_bpm);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_kmh, point.speed_kmh);
}

static void assert_not_found(const hr_speed_memory_t *memory, float center_bpm)
{
    speed_point_t point = { 0 };
    TEST_ASSERT_FALSE(hr_speed_memory_find(memory, center_bpm, &point));
}

// Centers 20 bpm apart reach 10 bpm each way, so together they see every slot
static void assert_empty(const hr_speed_memory_t *memory)
{
    for (int center_bpm = 5; center_bpm <= 265; center_bpm += 20) {
        assert_not_found(memory, (float)center_bpm);
    }
}

static void test_slot_keeps_newest_point(void)
{
    hr_speed_memory_t memory = { 0 };
    put(&memory, 135.0f, 8.0f);
    put(&memory, 139.0f, 8.5f);

    // 135 bpm would win the tie had it stayed
    assert_found(&memory, 137.0f, 139.0f, 8.5f);

    put(&memory, 140.0f, 9.0f);

    assert_found(&memory, 137.0f, 139.0f, 8.5f);
    assert_found(&memory, 141.0f, 140.0f, 9.0f);
}

static void test_nearest_point_within_10_bpm(void)
{
    hr_speed_memory_t too_far = { 0 };
    put(&too_far, 132.0f, 7.5f);
    assert_not_found(&too_far, 143.0f);

    hr_speed_memory_t memory = { 0 };
    put(&memory, 133.0f, 8.0f);
    assert_found(&memory, 143.0f, 133.0f, 8.0f);

    put(&memory, 141.0f, 9.0f);
    assert_found(&memory, 143.0f, 141.0f, 9.0f);
}

static void test_tie_takes_lower_heart_rate(void)
{
    hr_speed_memory_t memory = { 0 };
    put(&memory, 138.0f, 8.0f);
    put(&memory, 148.0f, 9.0f);

    assert_found(&memory, 143.0f, 138.0f, 8.0f);
}

static void test_half_bpm_center(void)
{
    hr_speed_memory_t memory = { 0 };
    put(&memory, 124.0f, 7.0f);
    put(&memory, 129.0f, 7.5f);

    assert_found(&memory, 126.5f, 124.0f, 7.0f);
}

static void test_blob_round_trip(void)
{
    hr_speed_memory_t saved = { 0 };
    put(&saved, 137.4f, 8.25f);
    put(&saved, 143.0f, 9.5f);
    uint8_t blob[HR_SPEED_MEMORY_BLOB_SIZE];
    hr_speed_memory_encode(&saved, blob);

    hr_speed_memory_t loaded = { 0 };
    TEST_ASSERT_TRUE(hr_speed_memory_decode(&loaded, blob, sizeof(blob)));

    assert_found(&loaded, 137.4f, 137.4f, 8.25f);
    assert_found(&loaded, 143.0f, 143.0f, 9.5f);
}

// One byte longer than a blob, so the length 210 can be read too
typedef struct { uint8_t bytes[HR_SPEED_MEMORY_BLOB_SIZE + 1]; } test_blob_t;

// A valid blob with the single point 137.4 bpm at 8.25 km/h
static test_blob_t valid_blob(void)
{
    hr_speed_memory_t memory = { 0 };
    put(&memory, 137.4f, 8.25f);
    test_blob_t blob = { { 0 } };
    hr_speed_memory_encode(&memory, blob.bytes);
    return blob;
}

static void set_uint16(test_blob_t *blob, size_t offset, uint16_t value)
{
    blob->bytes[offset] = (uint8_t)(value & 0xFF);
    blob->bytes[offset + 1] = (uint8_t)(value >> 8);
}

// The memory holds a point before the read, so an untouched memory fails too
static void assert_damaged(const test_blob_t *blob, size_t length)
{
    hr_speed_memory_t memory = { 0 };
    put(&memory, 143.0f, 9.5f);

    TEST_ASSERT_FALSE(hr_speed_memory_decode(&memory, blob->bytes, length));

    assert_empty(&memory);
}

static void test_damaged_blob_gives_empty_memory(void)
{
    test_blob_t blob = valid_blob();
    assert_damaged(&blob, 0);
    assert_damaged(&blob, 208);
    assert_damaged(&blob, 210);

    blob = valid_blob();
    blob.bytes[0] = 2;
    assert_damaged(&blob, HR_SPEED_MEMORY_BLOB_SIZE);

    // 140.0 bpm belongs to the next slot
    blob = valid_blob();
    set_uint16(&blob, ENTRY_HR_OFFSET, 1400);
    assert_damaged(&blob, HR_SPEED_MEMORY_BLOB_SIZE);

    // 30.01 km/h
    blob = valid_blob();
    set_uint16(&blob, ENTRY_SPEED_OFFSET, 3001);
    assert_damaged(&blob, HR_SPEED_MEMORY_BLOB_SIZE);

    // Heart rate without a speed
    blob = valid_blob();
    set_uint16(&blob, ENTRY_SPEED_OFFSET, 0);
    assert_damaged(&blob, HR_SPEED_MEMORY_BLOB_SIZE);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_slot_keeps_newest_point);
    RUN_TEST(test_nearest_point_within_10_bpm);
    RUN_TEST(test_tie_takes_lower_heart_rate);
    RUN_TEST(test_half_bpm_center);
    RUN_TEST(test_blob_round_trip);
    RUN_TEST(test_damaged_blob_gives_empty_memory);
    return UNITY_END();
}
