// Layout, defaults and validation of the stored settings; pure functions, nothing to clean up.
// Run: pio test -e native -f test_config_model
#include <math.h>
#include <string.h>
#include <unity.h>
#include "config_model.h"

#define FLOAT_TOLERANCE 0.001f

void setUp(void) {}
void tearDown(void) {}

static void fill_with_garbage(treadlink_config_t *config)
{
    memset(config, 0xa5, sizeof(*config));
}

static void assert_limits(float speed_max_kmh, float speed_min_kmh, uint8_t hr_max_bpm,
                          const treadlink_config_t *config)
{
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_max_kmh, config->speed_max_kmh);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_min_kmh, config->speed_min_kmh);
    TEST_ASSERT_EQUAL_UINT8(hr_max_bpm, config->hr_max_bpm);
}

// KA-2: a blob written by firmware before tl-z8m.1 keeps every field
static void test_v1_blob_keeps_fields_and_gets_default_limits(void)
{
    treadlink_config_v1_t blob;
    memset(&blob, 0, sizeof(blob));
    strcpy(blob.treadmill_addr, "AA:BB:CC:DD:EE:FF");
    blob.treadmill_addr_type = 1;
    strcpy(blob.treadmill_name, "CENTR-T3");
    blob.auto_connect = true;
    blob.cadence_factor = 1.5f;
    blob.cadence_offset = 115.0f;
    blob.speed_is_mph = true;
    blob.wifi_mode = 1;
    strcpy(blob.wifi_ssid, "dom");
    strcpy(blob.wifi_pass, "haslo123");
    treadlink_config_t config;
    fill_with_garbage(&config);

    TEST_ASSERT_TRUE(config_model_from_blob(&blob, sizeof(blob), &config));

    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:FF", config.treadmill_addr);
    TEST_ASSERT_EQUAL_UINT8(1, config.treadmill_addr_type);
    TEST_ASSERT_EQUAL_STRING("CENTR-T3", config.treadmill_name);
    TEST_ASSERT_TRUE(config.auto_connect);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.5f, config.cadence_factor);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 115.0f, config.cadence_offset);
    TEST_ASSERT_TRUE(config.speed_is_mph);
    TEST_ASSERT_EQUAL_UINT8(1, config.wifi_mode);
    TEST_ASSERT_EQUAL_STRING("dom", config.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("haslo123", config.wifi_pass);
    assert_limits(11.0f, 1.6f, 175, &config);
}

static void test_current_blob_round_trips_limits(void)
{
    treadlink_config_t blob;
    config_model_defaults(&blob);
    blob.speed_max_kmh = 12.5f;
    blob.speed_min_kmh = 2.0f;
    blob.hr_max_bpm = 180;
    treadlink_config_t config;
    fill_with_garbage(&config);

    TEST_ASSERT_TRUE(config_model_from_blob(&blob, sizeof(blob), &config));

    assert_limits(12.5f, 2.0f, 180, &config);
}

// A blob of a newer firmware (OTA rollback): fields this firmware knows are a prefix
static void test_longer_blob_keeps_known_fields(void)
{
    treadlink_config_t known;
    config_model_defaults(&known);
    known.wifi_mode = 1;
    strcpy(known.wifi_ssid, "dom");
    uint8_t blob[sizeof(treadlink_config_t) + 16];
    memset(blob, 0xAA, sizeof(blob));
    memcpy(blob, &known, sizeof(known));
    treadlink_config_t config;
    fill_with_garbage(&config);

    TEST_ASSERT_TRUE(config_model_from_blob(blob, sizeof(blob), &config));

    TEST_ASSERT_EQUAL_STRING("dom", config.wifi_ssid);
}

static void test_default_cadence_formula(void)
{
    treadlink_config_t config;

    config_model_defaults(&config);

    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.8f, config.cadence_factor);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 136.0f, config.cadence_offset);
}

static void test_unknown_blob_size_gives_defaults(void)
{
    const uint8_t blob[100] = {0};
    treadlink_config_t defaults;
    config_model_defaults(&defaults);
    treadlink_config_t config;
    fill_with_garbage(&config);

    TEST_ASSERT_FALSE(config_model_from_blob(blob, sizeof(blob), &config));

    TEST_ASSERT_EQUAL_MEMORY(&defaults, &config, sizeof(config));
}

static void test_stored_invalid_limits_fall_back_to_defaults(void)
{
    treadlink_config_t blob;
    config_model_defaults(&blob);
    strcpy(blob.treadmill_addr, "AA:BB:CC:DD:EE:FF");
    blob.speed_max_kmh = 30.0f;
    treadlink_config_t config;
    fill_with_garbage(&config);

    config_model_from_blob(&blob, sizeof(blob), &config);

    assert_limits(11.0f, 1.6f, 175, &config);
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:FF", config.treadmill_addr);
}

static void test_limits_valid_accepts_defaults_and_edges(void)
{
    TEST_ASSERT_TRUE(config_model_limits_valid(11.0f, 1.6f, 175));
    TEST_ASSERT_TRUE(config_model_limits_valid(16.0f, 8.0f, 220));
}

static void test_limits_valid_rejects_out_of_range(void)
{
    TEST_ASSERT_FALSE(config_model_limits_valid(16.1f, 1.6f, 175));
    TEST_ASSERT_FALSE(config_model_limits_valid(11.0f, 1.5f, 175));
    TEST_ASSERT_FALSE(config_model_limits_valid(11.0f, 8.1f, 175));
    TEST_ASSERT_FALSE(config_model_limits_valid(11.0f, 1.6f, 119));
    TEST_ASSERT_FALSE(config_model_limits_valid(11.0f, 1.6f, 221));
}

static void test_limits_valid_rejects_min_not_below_max(void)
{
    TEST_ASSERT_FALSE(config_model_limits_valid(2.0f, 2.0f, 175));
}

static void test_settings_valid_accepts_edges(void)
{
    TEST_ASSERT_TRUE(config_model_settings_valid(0.0f, 0.0f, 0));
    TEST_ASSERT_TRUE(config_model_settings_valid(10.0f, 250.0f, 1));
}

static void test_settings_valid_rejects_out_of_range(void)
{
    TEST_ASSERT_FALSE(config_model_settings_valid(10.5f, 120.0f, 0));
    TEST_ASSERT_FALSE(config_model_settings_valid(1.4f, -1.0f, 0));
    TEST_ASSERT_FALSE(config_model_settings_valid(1.4f, 251.0f, 0));
    TEST_ASSERT_FALSE(config_model_settings_valid(NAN, 120.0f, 0));
    TEST_ASSERT_FALSE(config_model_settings_valid(1.4f, 120.0f, 2));
    TEST_ASSERT_FALSE(config_model_settings_valid(1.4f, 120.0f, -1));
}

static void test_limits_equal_detects_hr_change(void)
{
    treadlink_config_t base;
    config_model_defaults(&base);
    treadlink_config_t other_hr = base;
    other_hr.hr_max_bpm = 176;
    treadlink_config_t close_speed = base;
    close_speed.speed_max_kmh = 11.04f;

    TEST_ASSERT_FALSE(config_model_limits_equal(&base, &other_hr));
    TEST_ASSERT_TRUE(config_model_limits_equal(&base, &close_speed));
}

static void test_ota_token_valid_accepts_printable_8_to_64_chars(void)
{
    TEST_ASSERT_TRUE(config_model_ota_token_valid("abcdefgh"));
    TEST_ASSERT_TRUE(config_model_ota_token_valid(
        "0123456789012345678901234567890123456789012345678901234567890123"));
    TEST_ASSERT_TRUE(config_model_ota_token_valid("A!b#9~x_"));
}

static void test_ota_token_valid_rejects_length_and_characters(void)
{
    TEST_ASSERT_FALSE(config_model_ota_token_valid(""));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcdefg"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid(
        "01234567890123456789012345678901234567890123456789012345678901234"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcd efgh"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcdefg\x80"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcdefg\t"));
}

static void test_ota_token_matches_only_identical_token(void)
{
    TEST_ASSERT_TRUE(config_model_ota_token_matches("secret-token", "secret-token"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", "secret-tokeN"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", "secret-toke"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", "secret-token1"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", ""));
}

static void test_ota_token_empty_stored_never_matches(void)
{
    TEST_ASSERT_FALSE(config_model_ota_token_matches("", ""));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("", "anything"));
}


static void test_ota_token_change_keeps_token_when_nothing_posted(void)
{
    TEST_ASSERT_EQUAL(OTA_TOKEN_KEEP, config_model_ota_token_change("secret-token", "", "", false));
    TEST_ASSERT_EQUAL(OTA_TOKEN_KEEP, config_model_ota_token_change("", "", "", false));
}

static void test_ota_token_change_first_token_needs_no_current(void)
{
    TEST_ASSERT_EQUAL(OTA_TOKEN_SET, config_model_ota_token_change("", "", "secret-token", false));
    TEST_ASSERT_EQUAL(OTA_TOKEN_INVALID, config_model_ota_token_change("", "", "short", false));
}

static void test_ota_token_change_of_stored_token_needs_current(void)
{
    TEST_ASSERT_EQUAL(OTA_TOKEN_UNAUTHORIZED,
                      config_model_ota_token_change("secret-token", "", "other-token", false));
    TEST_ASSERT_EQUAL(OTA_TOKEN_UNAUTHORIZED,
                      config_model_ota_token_change("secret-token", "wrong-token", "other-token", false));
    TEST_ASSERT_EQUAL(OTA_TOKEN_SET,
                      config_model_ota_token_change("secret-token", "secret-token", "other-token", false));
    TEST_ASSERT_EQUAL(OTA_TOKEN_INVALID,
                      config_model_ota_token_change("secret-token", "secret-token", "short", false));
}

static void test_ota_token_disable_needs_current(void)
{
    TEST_ASSERT_EQUAL(OTA_TOKEN_UNAUTHORIZED, config_model_ota_token_change("secret-token", "", "", true));
    TEST_ASSERT_EQUAL(OTA_TOKEN_CLEAR, config_model_ota_token_change("secret-token", "secret-token", "", true));
    TEST_ASSERT_EQUAL(OTA_TOKEN_CLEAR, config_model_ota_token_change("", "", "", true));
}

// "http://aaa…" of the given length, at most 199 characters
static const char *garmin_url_of_length(size_t length)
{
    static char url[200];
    TEST_ASSERT_LESS_THAN_size_t(sizeof(url), length);
    memset(url, 'a', length);
    memcpy(url, "http://", 7);
    url[length] = '\0';
    return url;
}

static void test_garmin_url_accepts_http_addresses(void)
{
    static const char *const addresses[] = {
        "", "http://192.168.1.10:8080", "https://garmin.example.com", "http://nas:65535/garmin/",
        "http://[fd00::10]:8080",
    };

    for (size_t i = 0; i < sizeof(addresses) / sizeof(addresses[0]); i++) {
        TEST_ASSERT_TRUE_MESSAGE(config_model_garmin_url_valid(addresses[i]), addresses[i]);
    }
    TEST_ASSERT_TRUE_MESSAGE(config_model_garmin_url_valid(garmin_url_of_length(128)), "128 characters");
}

static void test_garmin_url_rejects_other_texts(void)
{
    static const char *const texts[] = {
        "garmin.example.com", "ftp://a", "http://", "https://", "https://a b",
        "https://\xC5\xBC.pl",   // "ż" in UTF-8
        "https://a.pl?b=1", "https://a.pl/#b",
    };

    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
        TEST_ASSERT_FALSE_MESSAGE(config_model_garmin_url_valid(texts[i]), texts[i]);
    }
    TEST_ASSERT_FALSE_MESSAGE(config_model_garmin_url_valid(garmin_url_of_length(129)), "129 characters");
}

static void test_parse_mac_reverses_byte_order(void)
{
    const uint8_t expected[6] = {0x01, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA};
    uint8_t addr[6] = {0};

    TEST_ASSERT_TRUE(config_model_parse_mac("AA:BB:CC:DD:EE:01", addr));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, addr, 6);
}

static void test_parse_mac_accepts_lowercase(void)
{
    const uint8_t expected[6] = {0x01, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA};
    uint8_t addr[6] = {0};

    TEST_ASSERT_TRUE(config_model_parse_mac("aa:bb:cc:dd:ee:01", addr));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, addr, 6);
}

static void test_parse_mac_rejects_short(void)
{
    uint8_t addr[6] = {0};

    TEST_ASSERT_FALSE(config_model_parse_mac("AA:BB:CC", addr));
}

static void test_parse_mac_rejects_empty(void)
{
    uint8_t addr[6] = {0};

    TEST_ASSERT_FALSE(config_model_parse_mac("", addr));
}

static void test_parse_mac_rejects_malformed(void)
{
    static const char *const malformed[] = {
        "AA:BB:CC:DD:EE:FFjunk", "AA:BB:CC:DD:EE:FF:", "A:B:C:D:E:F",  "AA:BB:CC:DD:EE:F",
        "AA-BB-CC-DD-EE-FF",     " A:BB:CC:DD:EE:FF",  "+A:BB:CC:DD:EE:FF", "AA:BB:CC:DD:EE:GG",
        "AA:BB:CC:DD:EE:0x",
    };
    uint8_t addr[6] = {0};

    for (size_t i = 0; i < sizeof(malformed) / sizeof(malformed[0]); i++) {
        TEST_ASSERT_FALSE_MESSAGE(config_model_parse_mac(malformed[i], addr), malformed[i]);
    }
}

static void test_format_mac_round_trip(void)
{
    uint8_t addr[6];
    char text[CONFIG_MAC_TEXT_SIZE];

    TEST_ASSERT_TRUE(config_model_parse_mac("AA:BB:CC:DD:EE:01", addr));
    config_model_format_mac(addr, text);
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:01", text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_v1_blob_keeps_fields_and_gets_default_limits);
    RUN_TEST(test_current_blob_round_trips_limits);
    RUN_TEST(test_longer_blob_keeps_known_fields);
    RUN_TEST(test_default_cadence_formula);
    RUN_TEST(test_unknown_blob_size_gives_defaults);
    RUN_TEST(test_stored_invalid_limits_fall_back_to_defaults);
    RUN_TEST(test_limits_valid_accepts_defaults_and_edges);
    RUN_TEST(test_limits_valid_rejects_out_of_range);
    RUN_TEST(test_limits_valid_rejects_min_not_below_max);
    RUN_TEST(test_settings_valid_accepts_edges);
    RUN_TEST(test_settings_valid_rejects_out_of_range);
    RUN_TEST(test_limits_equal_detects_hr_change);
    RUN_TEST(test_ota_token_valid_accepts_printable_8_to_64_chars);
    RUN_TEST(test_ota_token_valid_rejects_length_and_characters);
    RUN_TEST(test_ota_token_matches_only_identical_token);
    RUN_TEST(test_ota_token_empty_stored_never_matches);
    RUN_TEST(test_ota_token_change_keeps_token_when_nothing_posted);
    RUN_TEST(test_ota_token_change_first_token_needs_no_current);
    RUN_TEST(test_ota_token_change_of_stored_token_needs_current);
    RUN_TEST(test_ota_token_disable_needs_current);
    RUN_TEST(test_garmin_url_accepts_http_addresses);
    RUN_TEST(test_garmin_url_rejects_other_texts);
    RUN_TEST(test_parse_mac_reverses_byte_order);
    RUN_TEST(test_parse_mac_accepts_lowercase);
    RUN_TEST(test_parse_mac_rejects_short);
    RUN_TEST(test_parse_mac_rejects_empty);
    RUN_TEST(test_parse_mac_rejects_malformed);
    RUN_TEST(test_format_mac_round_trip);
    return UNITY_END();
}
