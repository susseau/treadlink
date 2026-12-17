#include <stdlib.h>
#include <string.h>
#include <unity.h>
#include "api_json.h"
#include "cJSON.h"

#define PRINTED_MAX 256

static char s_printed[PRINTED_MAX];

void setUp(void) {}

void tearDown(void) {}

static const char *print_and_delete(cJSON *obj)
{
    TEST_ASSERT_NOT_NULL(obj);
    char *printed = cJSON_PrintUnformatted(obj);
    TEST_ASSERT_NOT_NULL(printed);
    strncpy(s_printed, printed, PRINTED_MAX - 1);
    s_printed[PRINTED_MAX - 1] = '\0';
    cJSON_free(printed);
    cJSON_Delete(obj);
    return s_printed;
}

static void test_control_status_reports_both_flags(void)
{
    const char *printed = print_and_delete(api_json_control_status(true, false));

    TEST_ASSERT_EQUAL_STRING("{\"has_control\":true,\"connected\":false}", printed);
}

static void test_control_status_all_false(void)
{
    const char *printed = print_and_delete(api_json_control_status(false, false));

    TEST_ASSERT_EQUAL_STRING("{\"has_control\":false,\"connected\":false}", printed);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_control_status_reports_both_flags);
    RUN_TEST(test_control_status_all_false);
    return UNITY_END();
}
