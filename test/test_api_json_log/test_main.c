// JSON of the event log; each test frees its JSON, nothing else to clean up.
// Run: pio test -e native -f test_api_json_log
#include <string.h>
#include <unity.h>
#include "api_json.h"
#include "cJSON.h"
#include "event_log_ring.h"
#include "../support/json_text.h"

void setUp(void) {}

void tearDown(void) {}

static void test_log_empty(void)
{
    const char *printed = print_and_delete(api_json_log(NULL, 0));

    TEST_ASSERT_EQUAL_STRING("[]", printed);
}

static void test_log_formats_entries(void)
{
    const event_log_entry_t entries[] = {
        {.id = 1, .level = 'I', .text = "Scan"},
        {.id = 2, .level = 'W', .text = "Lost"},
    };

    const char *printed = print_and_delete(api_json_log(entries, 2));

    TEST_ASSERT_EQUAL_STRING(
        "[{\"id\":1,\"level\":\"I\",\"text\":\"Scan\"},"
        "{\"id\":2,\"level\":\"W\",\"text\":\"Lost\"}]",
        printed);
}

static void test_log_escapes_text(void)
{
    const char *text = "a\"b\\c\nd\x01";
    const event_log_entry_t entry = {.id = 7, .level = 'E', .text = "a\"b\\c\nd\x01"};

    cJSON *parsed = print_and_parse(api_json_log(&entry, 1));

    const cJSON *text_item = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(parsed, 0), "text");
    TEST_ASSERT_TRUE(cJSON_IsString(text_item));
    TEST_ASSERT_EQUAL_STRING(text, text_item->valuestring);
    cJSON_Delete(parsed);
}

// Every quote doubles when escaped: the worst case for the printed size.
static void test_log_keeps_full_entry_text(void)
{
    event_log_entry_t entry = {.id = 1, .level = 'I'};
    memset(entry.text, '"', 127);
    entry.text[127] = '\0';

    cJSON *parsed = print_and_parse(api_json_log(&entry, 1));

    const cJSON *text_item = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(parsed, 0), "text");
    TEST_ASSERT_TRUE(cJSON_IsString(text_item));
    TEST_ASSERT_EQUAL_size_t(127, strlen(text_item->valuestring));
    cJSON_Delete(parsed);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_log_empty);
    RUN_TEST(test_log_formats_entries);
    RUN_TEST(test_log_escapes_text);
    RUN_TEST(test_log_keeps_full_entry_text);
    return UNITY_END();
}
