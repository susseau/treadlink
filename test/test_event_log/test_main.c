#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "event_log_ring.h"

static event_log_ring_t ring;
static event_log_entry_t out[EVENT_LOG_CAPACITY];

void setUp(void)
{
    memset(&ring, 0, sizeof ring);
    memset(out, 0, sizeof out);
}

void tearDown(void) {}

static void append_info_texts(const char *const texts[], size_t count)
{
    for (size_t i = 0; i < count; i++) {
        event_log_ring_append(&ring, 'I', texts[i]);
    }
}

static void append_numbered_infos(int count)
{
    for (int i = 1; i <= count; i++) {
        char text[12];
        snprintf(text, sizeof text, "e%d", i);
        event_log_ring_append(&ring, 'I', text);
    }
}

static void assert_entry(event_log_entry_t expected, const event_log_entry_t *actual)
{
    TEST_ASSERT_EQUAL_UINT32(expected.id, actual->id);
    TEST_ASSERT_EQUAL_CHAR(expected.level, actual->level);
    TEST_ASSERT_EQUAL_STRING(expected.text, actual->text);
}

void test_empty_ring_returns_nothing(void)
{
    size_t copied = event_log_ring_snapshot(&ring, 0, out, 50);

    TEST_ASSERT_EQUAL_size_t(0, copied);
}

void test_entries_come_oldest_first_with_ids_from_one(void)
{
    event_log_ring_append(&ring, 'I', "Scan");
    event_log_ring_append(&ring, 'W', "Lost");

    size_t copied = event_log_ring_snapshot(&ring, 0, out, 50);

    TEST_ASSERT_EQUAL_size_t(2, copied);
    assert_entry((event_log_entry_t){.id = 1, .level = 'I', .text = "Scan"}, &out[0]);
    assert_entry((event_log_entry_t){.id = 2, .level = 'W', .text = "Lost"}, &out[1]);
}

void test_snapshot_skips_entries_up_to_after_id(void)
{
    const char *const texts[] = {"a", "b", "c"};
    append_info_texts(texts, 3);

    size_t copied = event_log_ring_snapshot(&ring, 2, out, 50);

    TEST_ASSERT_EQUAL_size_t(1, copied);
    TEST_ASSERT_EQUAL_UINT32(3, out[0].id);
    TEST_ASSERT_EQUAL_STRING("c", out[0].text);
}

void test_snapshot_limited_to_max(void)
{
    const char *const texts[] = {"a", "b", "c"};
    append_info_texts(texts, 3);

    size_t copied = event_log_ring_snapshot(&ring, 0, out, 2);

    TEST_ASSERT_EQUAL_size_t(2, copied);
    TEST_ASSERT_EQUAL_UINT32(1, out[0].id);
    TEST_ASSERT_EQUAL_UINT32(2, out[1].id);
}

void test_full_ring_overwrites_oldest(void)
{
    append_numbered_infos(51);

    size_t copied = event_log_ring_snapshot(&ring, 0, out, 50);

    TEST_ASSERT_EQUAL_size_t(50, copied);
    assert_entry((event_log_entry_t){.id = 2, .level = 'I', .text = "e2"}, &out[0]);
    assert_entry((event_log_entry_t){.id = 51, .level = 'I', .text = "e51"}, &out[49]);
}

void test_snapshot_after_id_in_wrapped_ring(void)
{
    append_numbered_infos(53);

    size_t copied = event_log_ring_snapshot(&ring, 51, out, 50);

    TEST_ASSERT_EQUAL_size_t(2, copied);
    assert_entry((event_log_entry_t){.id = 52, .level = 'I', .text = "e52"}, &out[0]);
    assert_entry((event_log_entry_t){.id = 53, .level = 'I', .text = "e53"}, &out[1]);
}

void test_snapshot_after_id_older_than_oldest_kept(void)
{
    append_numbered_infos(53);

    size_t copied = event_log_ring_snapshot(&ring, 1, out, 50);

    TEST_ASSERT_EQUAL_size_t(50, copied);
    TEST_ASSERT_EQUAL_UINT32(4, out[0].id);
}

void test_long_text_truncated_to_limit(void)
{
    char long_text[201];
    memset(long_text, 'x', 200);
    long_text[200] = '\0';
    event_log_ring_append(&ring, 'I', long_text);

    size_t copied = event_log_ring_snapshot(&ring, 0, out, 50);

    TEST_ASSERT_EQUAL_size_t(1, copied);
    TEST_ASSERT_EQUAL_size_t(127, strlen(out[0].text));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_ring_returns_nothing);
    RUN_TEST(test_entries_come_oldest_first_with_ids_from_one);
    RUN_TEST(test_snapshot_skips_entries_up_to_after_id);
    RUN_TEST(test_snapshot_limited_to_max);
    RUN_TEST(test_full_ring_overwrites_oldest);
    RUN_TEST(test_snapshot_after_id_in_wrapped_ring);
    RUN_TEST(test_snapshot_after_id_older_than_oldest_kept);
    RUN_TEST(test_long_text_truncated_to_limit);
    return UNITY_END();
}
