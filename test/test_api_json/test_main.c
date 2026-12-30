// JSON of the HTTP API: response objects and the config body; each test frees its JSON, nothing else to clean up.
// Run: pio test -e native -f test_api_json
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unity.h>
#include "api_json.h"
#include "cJSON.h"
#include "config_model.h"
#include "event_log_ring.h"
#include "ftms_cp.h"
#include "settings_core.h"
#include "workout.h"

#define PRINTED_MAX 1024
// Starts with a zero byte, so the text form must keep leading zeros
#define WORKOUT_ID UINT64_C(0x00ab34cd56ef7890)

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
        .control = {FTMS_CP_GRANTED, 0},
        .reconnecting = false,
        .wifi_state = "connected",
        .wifi_ssid = "Home",
    };
}

static cJSON *idle_workout(void)
{
    const workout_status_t idle = {.state = WORKOUT_IDLE};
    return api_json_workout(&idle, 0, 0);
}

static workout_status_t running_workout(void)
{
    return (workout_status_t){
        .state = WORKOUT_RUNNING,
        .name = "Baza",
        .hr_low = 120,
        .hr_high = 140,
        .remaining_s = 600,
        .duration_s = 900,
        .distance_m = 2950,
        .has_target = false,
        .step = 1,
        .step_count = 2,
        .step_remaining_s = 240,
        .has_next = true,
        .next_step = {.hr_low = 130, .hr_high = 150, .duration_s = 360},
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
        "\"hr_bpm\":72,\"elapsed_s\":130,\"belt_stopped\":false,\"speed_is_mph\":false,\"treadmill_name\":\"Centr\","
        "\"treadmill_addr\":\"AA:BB:CC:DD:EE:FF\",\"has_control\":true,\"control\":\"granted\",\"control_retry_s\":0,"
        "\"reconnecting\":false,"
        "\"wifi_state\":\"connected\",\"wifi_ssid\":\"Home\","
        "\"workout\":{\"state\":\"idle\",\"id\":null,\"name\":null,\"hr_low\":null,"
        "\"hr_high\":null,\"remaining_s\":null,\"duration_s\":null,\"distance_m\":null,\"target_kmh\":null,"
        "\"step\":null,\"step_count\":null,\"repeat\":null,\"repeat_count\":null,"
        "\"step_remaining_s\":null,\"next_hr_low\":null,\"next_hr_high\":null,"
        "\"next_duration_s\":null,\"trace_rows\":0}}",
        printed);
}

static void assert_belt_stopped(bool belt_stopped)
{
    api_status_t status = base_status();
    status.belt_stopped = belt_stopped;

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(parsed, "belt_stopped");
    TEST_ASSERT_TRUE(cJSON_IsBool(item));
    TEST_ASSERT_EQUAL(belt_stopped, cJSON_IsTrue(item));
    cJSON_Delete(parsed);
}

static void test_status_has_belt_stopped(void)
{
    assert_belt_stopped(true);
    assert_belt_stopped(false);
}

static void assert_control_fields(const cJSON *parsed, bool has_control, const char *control,
                                  int retry_s)
{
    const cJSON *has_item = cJSON_GetObjectItemCaseSensitive(parsed, "has_control");
    const cJSON *control_item = cJSON_GetObjectItemCaseSensitive(parsed, "control");
    const cJSON *retry_item = cJSON_GetObjectItemCaseSensitive(parsed, "control_retry_s");
    TEST_ASSERT_TRUE(cJSON_IsBool(has_item));
    TEST_ASSERT_TRUE(cJSON_IsString(control_item));
    TEST_ASSERT_TRUE(cJSON_IsNumber(retry_item));
    TEST_ASSERT_EQUAL(has_control, cJSON_IsTrue(has_item));
    TEST_ASSERT_EQUAL_STRING(control, control_item->valuestring);
    TEST_ASSERT_EQUAL_INT(retry_s, retry_item->valueint);
}

static void test_status_denied_control_reports_retry(void)
{
    api_status_t status = base_status();
    status.control = (ftms_cp_status_t){FTMS_CP_DENIED, 7200};

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_control_fields(parsed, false, "denied", 8);
    cJSON_Delete(parsed);
}

static void test_status_requesting_control(void)
{
    api_status_t status = base_status();
    status.control = (ftms_cp_status_t){FTMS_CP_REQUESTING, 0};

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_control_fields(parsed, false, "requesting", 0);
    cJSON_Delete(parsed);
}

static void test_status_unsupported_control(void)
{
    api_status_t status = base_status();
    status.control = (ftms_cp_status_t){FTMS_CP_UNSUPPORTED, 0};

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_control_fields(parsed, false, "unsupported", 0);
    cJSON_Delete(parsed);
}

static void test_status_retry_only_when_denied(void)
{
    api_status_t status = base_status();
    status.control = (ftms_cp_status_t){FTMS_CP_GRANTED, 7200};

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_control_fields(parsed, true, "granted", 0);
    cJSON_Delete(parsed);
}

static void assert_wifi_fields(const cJSON *parsed, const char *state, const char *ssid)
{
    const cJSON *state_item = cJSON_GetObjectItemCaseSensitive(parsed, "wifi_state");
    const cJSON *ssid_item = cJSON_GetObjectItemCaseSensitive(parsed, "wifi_ssid");
    TEST_ASSERT_TRUE(cJSON_IsString(state_item));
    TEST_ASSERT_TRUE(cJSON_IsString(ssid_item));
    TEST_ASSERT_EQUAL_STRING(state, state_item->valuestring);
    TEST_ASSERT_EQUAL_STRING(ssid, ssid_item->valuestring);
}

static void test_status_reports_connecting_with_ssid(void)
{
    api_status_t status = base_status();
    status.wifi_state = "connecting";

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_wifi_fields(parsed, "connecting", "Home");
    cJSON_Delete(parsed);
}

static void test_status_reports_ap_fallback_with_ssid(void)
{
    api_status_t status = base_status();
    status.wifi_state = "ap_fallback";
    status.wifi_ssid = "Pix";

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_wifi_fields(parsed, "ap_fallback", "Pix");
    cJSON_Delete(parsed);
}

static void test_status_reports_ap_with_empty_ssid(void)
{
    api_status_t status = base_status();
    status.wifi_state = "ap";
    status.wifi_ssid = "";

    cJSON *parsed = print_and_parse(api_json_status(&status, idle_workout()));

    assert_wifi_fields(parsed, "ap", "");
    cJSON_Delete(parsed);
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

    const char *printed = print_and_delete(api_json_workout(&workout, WORKOUT_ID, 5));

    TEST_ASSERT_EQUAL_STRING(
        "{\"state\":\"running\",\"id\":\"00ab34cd56ef7890\",\"name\":\"Baza\",\"hr_low\":120,\"hr_high\":140,\"remaining_s\":600,\"duration_s\":900,"
        "\"distance_m\":2950,\"target_kmh\":null,\"step\":1,\"step_count\":2,\"repeat\":null,\"repeat_count\":null,"
        "\"step_remaining_s\":240,\"next_hr_low\":130,\"next_hr_high\":150,"
        "\"next_duration_s\":360,\"trace_rows\":5}",
        printed);
}

static void test_workout_without_name(void)
{
    workout_status_t workout = running_workout();
    workout.name[0] = '\0';

    const char *printed = print_and_delete(api_json_workout(&workout, WORKOUT_ID, 5));

    TEST_ASSERT_EQUAL_STRING(
        "{\"state\":\"running\",\"id\":\"00ab34cd56ef7890\",\"name\":null,\"hr_low\":120,\"hr_high\":140,\"remaining_s\":600,\"duration_s\":900,"
        "\"distance_m\":2950,\"target_kmh\":null,\"step\":1,\"step_count\":2,\"repeat\":null,\"repeat_count\":null,"
        "\"step_remaining_s\":240,\"next_hr_low\":130,\"next_hr_high\":150,"
        "\"next_duration_s\":360,\"trace_rows\":5}",
        printed);
}

static void test_workout_in_group_with_next_step(void)
{
    workout_status_t workout = running_workout();
    workout.step = 4;
    workout.step_count = 7;
    workout.repeat = 2;
    workout.repeat_count = 3;
    workout.step_remaining_s = 95;
    workout.next_step = (workout_step_t){.hr_low = 115, .hr_high = 138, .duration_s = 180};

    const char *printed = print_and_delete(api_json_workout(&workout, WORKOUT_ID, 5));

    TEST_ASSERT_EQUAL_STRING(
        "{\"state\":\"running\",\"id\":\"00ab34cd56ef7890\",\"name\":\"Baza\",\"hr_low\":120,\"hr_high\":140,\"remaining_s\":600,\"duration_s\":900,"
        "\"distance_m\":2950,\"target_kmh\":null,\"step\":4,\"step_count\":7,\"repeat\":2,\"repeat_count\":3,"
        "\"step_remaining_s\":95,\"next_hr_low\":115,\"next_hr_high\":138,"
        "\"next_duration_s\":180,\"trace_rows\":5}",
        printed);
}

static void test_last_step_outside_group(void)
{
    workout_status_t workout = running_workout();
    workout.step = 2;
    workout.remaining_s = 95;
    workout.step_remaining_s = 95;
    workout.has_next = false;

    const char *printed = print_and_delete(api_json_workout(&workout, WORKOUT_ID, 5));

    TEST_ASSERT_EQUAL_STRING(
        "{\"state\":\"running\",\"id\":\"00ab34cd56ef7890\",\"name\":\"Baza\",\"hr_low\":120,\"hr_high\":140,\"remaining_s\":95,\"duration_s\":900,"
        "\"distance_m\":2950,\"target_kmh\":null,\"step\":2,\"step_count\":2,\"repeat\":null,\"repeat_count\":null,"
        "\"step_remaining_s\":95,\"next_hr_low\":null,\"next_hr_high\":null,"
        "\"next_duration_s\":null,\"trace_rows\":5}",
        printed);
}

static void test_workout_with_target_rounds_to_one_decimal(void)
{
    workout_status_t workout = running_workout();
    workout.has_target = true;
    workout.target_kmh = 5.25f;

    cJSON *parsed = print_and_parse(api_json_workout(&workout, WORKOUT_ID, 5));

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

    const char *printed = print_and_delete(api_json_config(&config, false));

    TEST_ASSERT_EQUAL_STRING(
        "{\"treadmill_addr\":\"AA:BB:CC:DD:EE:FF\",\"treadmill_name\":\"Centr\","
        "\"auto_connect\":true,\"cadence_factor\":1.4,\"cadence_offset\":120,"
        "\"speed_is_mph\":false,\"wifi_mode\":1,\"wifi_ssid\":\"Dom\","
        "\"speed_max_kmh\":11,\"speed_min_kmh\":1.6,\"hr_max_bpm\":175,"
        "\"ota_token_set\":false}",
        printed);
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

    cJSON *parsed = print_and_parse(api_json_config(&config, false));

    assert_config_number(parsed, "cadence_factor", 1.46);
    assert_config_number(parsed, "cadence_offset", 118.3);
    assert_config_number(parsed, "speed_max_kmh", 12.3);
    assert_config_number(parsed, "speed_min_kmh", 1.7);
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
    RUN_TEST(test_control_status_reports_both_flags);
    RUN_TEST(test_control_status_all_false);
    RUN_TEST(test_status_keeps_panel_keys);
    RUN_TEST(test_status_has_belt_stopped);
    RUN_TEST(test_status_denied_control_reports_retry);
    RUN_TEST(test_status_requesting_control);
    RUN_TEST(test_status_unsupported_control);
    RUN_TEST(test_status_retry_only_when_denied);
    RUN_TEST(test_status_reports_connecting_with_ssid);
    RUN_TEST(test_status_reports_ap_fallback_with_ssid);
    RUN_TEST(test_status_reports_ap_with_empty_ssid);
    RUN_TEST(test_status_rounds_speed_to_two_decimals);
    RUN_TEST(test_status_rounds_incline_to_one_decimal);
    RUN_TEST(test_status_escapes_quote_and_control_chars);
    RUN_TEST(test_status_without_workout_is_null);
    RUN_TEST(test_workout_without_target);
    RUN_TEST(test_workout_without_name);
    RUN_TEST(test_workout_in_group_with_next_step);
    RUN_TEST(test_last_step_outside_group);
    RUN_TEST(test_workout_with_target_rounds_to_one_decimal);
    RUN_TEST(test_config_keeps_panel_keys);
    RUN_TEST(test_config_omits_wifi_password);
    RUN_TEST(test_config_escapes_name_and_ssid);
    RUN_TEST(test_config_rounds_numbers);
    RUN_TEST(test_scan_results_empty);
    RUN_TEST(test_scan_results_formats_entry);
    RUN_TEST(test_scan_results_escapes_name);
    RUN_TEST(test_log_empty);
    RUN_TEST(test_log_formats_entries);
    RUN_TEST(test_log_escapes_text);
    RUN_TEST(test_log_keeps_full_entry_text);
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
