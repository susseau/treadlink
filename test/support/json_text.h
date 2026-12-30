// Text of a cJSON object for tests; a header, so that each test program has its own buffer
#pragma once

#include <string.h>
#include <unity.h>
#include "cJSON.h"

#define PRINTED_MAX 1024

static char s_printed[PRINTED_MAX];

static inline const char *print_and_delete(cJSON *obj)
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

// Parses the printed object back, so numbers are checked as the panel sees them.
static inline cJSON *print_and_parse(cJSON *obj)
{
    cJSON *parsed = cJSON_Parse(print_and_delete(obj));
    TEST_ASSERT_NOT_NULL(parsed);
    return parsed;
}
