// JSON of the settings: the response and the update body; each test frees its JSON, nothing else to clean up.
// Run: pio test -e native -f test_api_json_config
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "api_json.h"
#include "cJSON.h"
#include "config_model.h"
#include "../support/json_text.h"
#include "settings_core.h"

void setUp(void) {}

void tearDown(void) {}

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

    const char *printed = print_and_delete(api_json_config(&config, false, "https://garmin.example.com"));

    TEST_ASSERT_EQUAL_STRING(
        "{\"treadmill_addr\":\"AA:BB:CC:DD:EE:FF\",\"treadmill_name\":\"Centr\","
        "\"auto_connect\":true,\"cadence_factor\":1.8,\"cadence_offset\":136,"
        "\"speed_is_mph\":false,\"wifi_mode\":1,\"wifi_ssid\":\"Dom\","
        "\"speed_max_kmh\":11,\"speed_min_kmh\":1.6,\"hr_max_bpm\":175,"
        "\"ota_token_set\":false,\"garmin_url\":\"https://garmin.example.com\"}",
        printed);
}

static void test_config_without_garmin_url_has_empty_text(void)
{
    const treadlink_config_t config = base_config();

    const char *printed = print_and_delete(api_json_config(&config, false, ""));

    TEST_ASSERT_NOT_NULL(strstr(printed, "\"ota_token_set\":false,\"garmin_url\":\"\"}"));
}

static void test_config_omits_wifi_password(void)
{
    const treadlink_config_t config = base_config();

    cJSON *obj = api_json_config(&config, false, "");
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

    cJSON *parsed = print_and_parse(api_json_config(&config, false, ""));

    const cJSON *name_item = cJSON_GetObjectItemCaseSensitive(parsed, "treadmill_name");
    const cJSON *ssid_item = cJSON_GetObjectItemCaseSensitive(parsed, "wifi_ssid");
    TEST_ASSERT_TRUE(cJSON_IsString(name_item));
    TEST_ASSERT_TRUE(cJSON_IsString(ssid_item));
    TEST_ASSERT_EQUAL_STRING(name, name_item->valuestring);
    TEST_ASSERT_EQUAL_STRING(ssid, ssid_item->valuestring);
    cJSON_Delete(parsed);
}

static void assert_config_number(const cJSON *parsed, const char *key, double expected)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, key);
    TEST_ASSERT_TRUE_MESSAGE(cJSON_IsNumber(item), key);
    TEST_ASSERT_TRUE_MESSAGE(item->valuedouble == expected, key);
}

static void test_config_rounds_numbers(void)
{
    treadlink_config_t config = base_config();
    config.cadence_factor = 1.456f;
    config.cadence_offset = 118.26f;
    config.speed_max_kmh = 12.34f;
    config.speed_min_kmh = 1.66f;

    cJSON *parsed = print_and_parse(api_json_config(&config, false, ""));

    assert_config_number(parsed, "cadence_factor", 1.46);
    assert_config_number(parsed, "cadence_offset", 118.3);
    assert_config_number(parsed, "speed_max_kmh", 12.3);
    assert_config_number(parsed, "speed_min_kmh", 1.7);
    cJSON_Delete(parsed);
}

// Parses body and fills update; returns the parser result.
static bool parse_update(const char *body, settings_update_t *update)
{
    cJSON *json = cJSON_Parse(body);
    TEST_ASSERT_NOT_NULL(json);
    bool ok = api_json_config_update(json, update);
    cJSON_Delete(json);
    return ok;
}

static void test_update_rejects_string_speed(void)
{
    settings_update_t update;

    TEST_ASSERT_FALSE(parse_update("{\"speed_max_kmh\":\"x\"}", &update));
}

static void test_update_rejects_fractional_hr(void)
{
    settings_update_t update;

    TEST_ASSERT_FALSE(parse_update("{\"hr_max_bpm\":175.5}", &update));
}

static void test_update_reads_limits(void)
{
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update("{\"speed_max_kmh\":12.5,\"hr_max_bpm\":180}", &update));

    TEST_ASSERT_TRUE(update.has_speed_max_kmh);
    TEST_ASSERT_EQUAL_FLOAT(12.5f, update.speed_max_kmh);
    TEST_ASSERT_TRUE(update.has_hr_max_bpm);
    TEST_ASSERT_EQUAL_INT(180, update.hr_max_bpm);
    TEST_ASSERT_FALSE(update.has_speed_min_kmh);
    TEST_ASSERT_FALSE(update.has_cadence_factor);
    TEST_ASSERT_FALSE(update.has_cadence_offset);
    TEST_ASSERT_FALSE(update.has_wifi_mode);
    TEST_ASSERT_FALSE(update.has_wifi_ssid);
    TEST_ASSERT_FALSE(update.has_wifi_pass);
    TEST_ASSERT_FALSE(update.has_auto_connect);
    TEST_ASSERT_FALSE(update.has_speed_is_mph);
}

static void test_update_reads_wifi_mode(void)
{
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update("{\"wifi_mode\":1}", &update));

    TEST_ASSERT_TRUE(update.has_wifi_mode);
    TEST_ASSERT_EQUAL_INT(1, update.wifi_mode);
}

static void test_update_fractional_wifi_mode_is_invalid(void)
{
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update("{\"wifi_mode\":1.5}", &update));

    TEST_ASSERT_TRUE(update.has_wifi_mode);
    TEST_ASSERT_EQUAL_INT(-1, update.wifi_mode);
}

static void test_update_ignores_non_number_wifi_mode(void)
{
    settings_update_t string_update;
    settings_update_t bool_update;

    TEST_ASSERT_TRUE(parse_update("{\"wifi_mode\":\"1\"}", &string_update));
    TEST_ASSERT_TRUE(parse_update("{\"wifi_mode\":true}", &bool_update));

    TEST_ASSERT_FALSE(string_update.has_wifi_mode);
    TEST_ASSERT_FALSE(bool_update.has_wifi_mode);
}

static void test_update_ignores_wrong_type_cadence(void)
{
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update("{\"cadence_factor\":\"x\"}", &update));

    TEST_ASSERT_FALSE(update.has_cadence_factor);
}

static void test_update_reads_empty_wifi_pass(void)
{
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update("{\"wifi_pass\":\"\"}", &update));

    TEST_ASSERT_TRUE(update.has_wifi_pass);
    TEST_ASSERT_EQUAL_STRING("", update.wifi_pass);
}

static void test_update_keeps_too_long_token_detectable(void)
{
    char body[128];
    char token[71];
    memset(token, 'a', 70);
    token[70] = '\0';
    snprintf(body, sizeof(body), "{\"ota_token\":\"%s\"}", token);
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update(body, &update));

    TEST_ASSERT_TRUE(strlen(update.ota_token) > OTA_TOKEN_MAX_LEN);
}

static void test_update_reads_ota_disable(void)
{
    settings_update_t update;

    TEST_ASSERT_TRUE(parse_update("{\"ota_disable\":true}", &update));

    TEST_ASSERT_TRUE(update.ota_disable);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_config_keeps_panel_keys);
    RUN_TEST(test_config_without_garmin_url_has_empty_text);
    RUN_TEST(test_config_omits_wifi_password);
    RUN_TEST(test_config_escapes_name_and_ssid);
    RUN_TEST(test_config_rounds_numbers);
    RUN_TEST(test_update_rejects_string_speed);
    RUN_TEST(test_update_rejects_fractional_hr);
    RUN_TEST(test_update_reads_limits);
    RUN_TEST(test_update_reads_wifi_mode);
    RUN_TEST(test_update_fractional_wifi_mode_is_invalid);
    RUN_TEST(test_update_ignores_non_number_wifi_mode);
    RUN_TEST(test_update_ignores_wrong_type_cadence);
    RUN_TEST(test_update_reads_empty_wifi_pass);
    RUN_TEST(test_update_keeps_too_long_token_detectable);
    RUN_TEST(test_update_reads_ota_disable);
    return UNITY_END();
}
