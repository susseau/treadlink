#include <stdlib.h>
#include <string.h>
#include <unity.h>
#include "api_json.h"
#include "cJSON.h"
#include "config_model.h"
#include "event_log_ring.h"
#include "workout.h"

#define PRINTED_MAX 512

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

static api_status_t base_status(void)
{
    return (api_status_t){
        .version = "0.1.3",
        .treadmill_connected = true,
        .garmin_connected = true,
        .speed_kmh = 3.4f,
        .cadence_spm = 120,
        .distance_m = 150,
        .incline_pct = 2.5f,
        .hr_bpm = 72,
        .elapsed_s = 130,
        .speed_is_mph = false,
        .treadmill_name = "Centr",
        .treadmill_addr = "AA:BB:CC:DD:EE:FF",
        .has_control = true,
        .reconnecting = false,
        .reconnect_attempts = 0,
    };
}

static cJSON *idle_workout(void)
{
    const workout_status_t idle = {.state = WORKOUT_IDLE};
    return api_json_workout(&idle, 0);
}

static workout_status_t running_workout(void)
{
    return (workout_status_t){
        .state = WORKOUT_RUNNING,
        .hr_low = 120,
        .hr_high = 140,
        .remaining_s = 600,
        .has_target = false,
    };
}

// Parses the printed object back, so numbers are checked as the panel sees them.
static cJSON *print_and_parse(cJSON *obj)
{
    cJSON *parsed = cJSON_Parse(print_and_delete(obj));
    TEST_ASSERT_NOT_NULL(parsed);
    return parsed;
}

static void test_status_keeps_panel_keys(void)
{
    const api_status_t status = base_status();

    const char *printed = print_and_delete(api_json_status(&status, idle_workout()));

    TEST_ASSERT_EQUAL_STRING(
        "{\"version\":\"0.1.3\",\"treadmill_connected\":true,\"garmin_connected\":true,"
        "\"speed_kmh\":3.4,\"cadence_spm\":120,\"distance_m\":150,\"incline_pct\":2.5,"
        "\"hr_bpm\":72,\"elapsed_s\":130,\"speed_is_mph\":false,\"treadmill_name\":\"Centr\","
        "\"treadmill_addr\":\"AA:BB:CC:DD:EE:FF\",\"has_control\":true,\"reconnecting\":false,"
        "\"reconnect_attempts\":0,\"workout\":{\"state\":\"idle\",\"hr_low\":null,"
        "\"hr_high\":null,\"remaining_s\":null,\"target_kmh\":null,\"trace_rows\":0}}",
        printed);
}

static void test_status_rounds_speed_to_two_decimals(void)
{
    api_status_t status = base_status();
    status.speed_kmh = 3.456f;

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, "speed_kmh");
    TEST_ASSERT_NOT_NULL(item);
    TEST_ASSERT_TRUE(item->valuedouble == 3.46);
    cJSON_Delete(parsed);
}

static void test_status_rounds_incline_to_one_decimal(void)
{
    api_status_t status = base_status();
    status.incline_pct = 2.46f;

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, "incline_pct");
    TEST_ASSERT_NOT_NULL(item);
    TEST_ASSERT_TRUE(item->valuedouble == 2.5);
    cJSON_Delete(parsed);
}

static void test_status_escapes_quote_and_control_chars(void)
{
    const char *name = "Run\"R\\x\x01";
    api_status_t status = base_status();
    status.treadmill_name = name;

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, "treadmill_name");
    TEST_ASSERT_TRUE(cJSON_IsString(item));
    TEST_ASSERT_EQUAL_STRING(name, item->valuestring);
    cJSON_Delete(parsed);
}

static void test_status_without_workout_is_null(void)
{
    const api_status_t status = base_status();

    TEST_ASSERT_NULL(api_json_status(&status, NULL));
}

static void test_workout_without_target(void)
{
    const workout_status_t workout = running_workout();

    const char *printed = print_and_delete(api_json_workout(&workout, 5));

    TEST_ASSERT_EQUAL_STRING(
        "{\"state\":\"running\",\"hr_low\":120,\"hr_high\":140,\"remaining_s\":600,"
        "\"target_kmh\":null,\"trace_rows\":5}",
        printed);
}

static void test_workout_with_target_rounds_to_one_decimal(void)
{
    workout_status_t workout = running_workout();
    workout.has_target = true;
    workout.target_kmh = 5.25f;

    cJSON *parsed = print_and_parse(api_json_workout(&workout, 5));

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, "target_kmh");
    TEST_ASSERT_NOT_NULL(item);
    TEST_ASSERT_TRUE(item->valuedouble == 5.3);
    cJSON_Delete(parsed);
}

static treadlink_config_t base_config(void)
{
    treadlink_config_t config;
    config_model_defaults(&config);
    strcpy(config.treadmill_addr, "AA:BB:CC:DD:EE:FF");
    strcpy(config.treadmill_name, "Centr");
    strcpy(config.wifi_ssid, "Dom");
    strcpy(config.wifi_pass, "sekret123");
    config.auto_connect = true;
    config.wifi_mode = 1;
    return config;
}

static void test_config_keeps_panel_keys(void)
{
    const treadlink_config_t config = base_config();

    cJSON *parsed = print_and_parse(api_json_config(&config, false));

    static const char *const keys[] = {
        "treadmill_addr", "treadmill_name", "auto_connect", "cadence_factor",
        "cadence_offset", "speed_is_mph", "wifi_mode", "wifi_ssid",
        "speed_max_kmh", "speed_min_kmh", "hr_max_bpm", "ota_token_set",
    };
    const cJSON *child = parsed->child;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        TEST_ASSERT_NOT_NULL(child);
        TEST_ASSERT_EQUAL_STRING(keys[i], child->string);
        child = child->next;
    }
    TEST_ASSERT_NULL(child);
    TEST_ASSERT_TRUE(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(parsed, "ota_token_set")));
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetObjectItemCaseSensitive(parsed, "wifi_mode")->valueint);
    cJSON_Delete(parsed);
}

static void test_config_omits_wifi_password(void)
{
    const treadlink_config_t config = base_config();

    cJSON *obj = api_json_config(&config, false);
    TEST_ASSERT_NOT_NULL(obj);
    TEST_ASSERT_NULL(cJSON_GetObjectItem(obj, "wifi_pass"));
    const char *printed = print_and_delete(obj);

    TEST_ASSERT_NULL(strstr(printed, "sekret123"));
}

static void test_config_escapes_name_and_ssid(void)
{
    const char *name = "A\"B\x02";
    const char *ssid = "x\\y\x1f";
    treadlink_config_t config = base_config();
    strcpy(config.treadmill_name, name);
    strcpy(config.wifi_ssid, ssid);

    cJSON *parsed = print_and_parse(api_json_config(&config, false));

    const cJSON *name_item = cJSON_GetObjectItemCaseSensitive(parsed, "treadmill_name");
    const cJSON *ssid_item = cJSON_GetObjectItemCaseSensitive(parsed, "wifi_ssid");
    TEST_ASSERT_TRUE(cJSON_IsString(name_item));
    TEST_ASSERT_TRUE(cJSON_IsString(ssid_item));
    TEST_ASSERT_EQUAL_STRING(name, name_item->valuestring);
    TEST_ASSERT_EQUAL_STRING(ssid, ssid_item->valuestring);
    cJSON_Delete(parsed);
}

static void test_config_rounds_cadence_factor(void)
{
    treadlink_config_t config = base_config();
    config.cadence_factor = 1.456f;

    cJSON *parsed = print_and_parse(api_json_config(&config, false));

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, "cadence_factor");
    TEST_ASSERT_NOT_NULL(item);
    TEST_ASSERT_TRUE(item->valuedouble == 1.46);
    cJSON_Delete(parsed);
}

static void test_scan_results_empty(void)
{
    const char *printed = print_and_delete(api_json_scan_results(NULL, 0));

    TEST_ASSERT_EQUAL_STRING("[]", printed);
}

static void test_scan_results_formats_entry(void)
{
    const api_scan_entry_t entry = {
        .addr = {0xFF, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA},
        .addr_type = 1,
        .name = "Centr",
        .rssi = -60,
    };

    const char *printed = print_and_delete(api_json_scan_results(&entry, 1));

    TEST_ASSERT_EQUAL_STRING(
        "[{\"addr\":\"AA:BB:CC:DD:EE:FF\",\"addr_type\":1,\"name\":\"Centr\",\"rssi\":-60}]",
        printed);
}

static void test_scan_results_escapes_name(void)
{
    const char *name = "C\"x\x03";
    const api_scan_entry_t entry = {.name = name};

    cJSON *parsed = print_and_parse(api_json_scan_results(&entry, 1));

    const cJSON *name_item = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(parsed, 0), "name");
    TEST_ASSERT_TRUE(cJSON_IsString(name_item));
    TEST_ASSERT_EQUAL_STRING(name, name_item->valuestring);
    cJSON_Delete(parsed);
}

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
    RUN_TEST(test_control_status_reports_both_flags);
    RUN_TEST(test_control_status_all_false);
    RUN_TEST(test_status_keeps_panel_keys);
    RUN_TEST(test_status_rounds_speed_to_two_decimals);
    RUN_TEST(test_status_rounds_incline_to_one_decimal);
    RUN_TEST(test_status_escapes_quote_and_control_chars);
    RUN_TEST(test_status_without_workout_is_null);
    RUN_TEST(test_workout_without_target);
    RUN_TEST(test_workout_with_target_rounds_to_one_decimal);
    RUN_TEST(test_config_keeps_panel_keys);
    RUN_TEST(test_config_omits_wifi_password);
    RUN_TEST(test_config_escapes_name_and_ssid);
    RUN_TEST(test_config_rounds_cadence_factor);
    RUN_TEST(test_scan_results_empty);
    RUN_TEST(test_scan_results_formats_entry);
    RUN_TEST(test_scan_results_escapes_name);
    RUN_TEST(test_log_empty);
    RUN_TEST(test_log_formats_entries);
    RUN_TEST(test_log_escapes_text);
    RUN_TEST(test_log_keeps_full_entry_text);
    return UNITY_END();
}
