#include <string.h>
#include <unity.h>
#include "json_list.h"

#define CANARY 0x5A

void setUp(void) {}
void tearDown(void) {}

static void test_empty_list(void)
{
    char buf[16];
    json_list_t list;

    json_list_begin(&list, buf, sizeof(buf));
    size_t length = json_list_end(&list);

    TEST_ASSERT_EQUAL_STRING("[]", buf);
    TEST_ASSERT_EQUAL_size_t(2, length);
}

static void test_items_separated_by_comma(void)
{
    char buf[32];
    json_list_t list;
    json_list_begin(&list, buf, sizeof(buf));

    bool first_added = json_list_add(&list, "{\"a\":%d}", 1);
    bool second_added = json_list_add(&list, "{\"a\":%d}", 2);
    json_list_end(&list);

    TEST_ASSERT_TRUE(first_added);
    TEST_ASSERT_TRUE(second_added);
    TEST_ASSERT_EQUAL_STRING("[{\"a\":1},{\"a\":2}]", buf);
}

static void test_item_that_does_not_fit_is_skipped(void)
{
    char buf[12];
    json_list_t list;
    json_list_begin(&list, buf, sizeof(buf));

    bool first_added = json_list_add(&list, "%s", "12345");
    bool second_added = json_list_add(&list, "%s", "67890");
    size_t length = json_list_end(&list);

    TEST_ASSERT_TRUE(first_added);
    TEST_ASSERT_FALSE(second_added);
    TEST_ASSERT_EQUAL_STRING("[12345]", buf);
    TEST_ASSERT_EQUAL_size_t(7, length);
}

static void test_exact_fit_leaves_room_for_bracket(void)
{
    char buf[8];
    json_list_t list;
    json_list_begin(&list, buf, sizeof(buf));

    bool added = json_list_add(&list, "%s", "12345");
    json_list_end(&list);

    TEST_ASSERT_TRUE(added);
    TEST_ASSERT_EQUAL_STRING("[12345]", buf);
}

static void test_no_write_past_buffer(void)
{
    char memory[32];
    memset(memory, CANARY, sizeof(memory));
    json_list_t list;
    json_list_begin(&list, memory, 10);

    for (int i = 0; i < 5; i++) {
        json_list_add(&list, "%s", "abcd");
    }
    json_list_end(&list);

    for (size_t i = 10; i < sizeof(memory); i++) {
        TEST_ASSERT_EQUAL_HEX8(CANARY, (unsigned char)memory[i]);
    }
    TEST_ASSERT_LESS_THAN_size_t(10, strlen(memory));
}

// Fits without the "]" byte: a list that took it would write NUL past the buffer
static void test_item_taking_bracket_byte_is_skipped(void)
{
    char memory[16];
    memset(memory, CANARY, sizeof(memory));
    json_list_t list;
    json_list_begin(&list, memory, 8);

    bool added = json_list_add(&list, "%s", "123456");
    size_t len = json_list_end(&list);

    TEST_ASSERT_FALSE(added);
    TEST_ASSERT_EQUAL_STRING("[]", memory);
    TEST_ASSERT_EQUAL_size_t(2, len);
    for (size_t i = 8; i < sizeof(memory); i++) {
        TEST_ASSERT_EQUAL_HEX8(CANARY, (unsigned char)memory[i]);
    }
}

static void test_item_after_comma_taking_bracket_byte_is_skipped(void)
{
    char memory[16];
    memset(memory, CANARY, sizeof(memory));
    json_list_t list;
    json_list_begin(&list, memory, 10);

    TEST_ASSERT_TRUE(json_list_add(&list, "%s", "ab"));
    TEST_ASSERT_FALSE(json_list_add(&list, "%s", "cdefg"));
    json_list_end(&list);

    TEST_ASSERT_EQUAL_STRING("[ab]", memory);
    for (size_t i = 10; i < sizeof(memory); i++) {
        TEST_ASSERT_EQUAL_HEX8(CANARY, (unsigned char)memory[i]);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_list);
    RUN_TEST(test_items_separated_by_comma);
    RUN_TEST(test_item_that_does_not_fit_is_skipped);
    RUN_TEST(test_exact_fit_leaves_room_for_bracket);
    RUN_TEST(test_no_write_past_buffer);
    RUN_TEST(test_item_taking_bracket_byte_is_skipped);
    RUN_TEST(test_item_after_comma_taking_bracket_byte_is_skipped);
    return UNITY_END();
}
