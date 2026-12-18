#include <string.h>
#include <unity.h>
#include "settings_core.h"

#define FLOAT_TOLERANCE 0.001f
#define FAKE_ENTRY_COUNT 2
#define FAKE_VALUE_MAX 600

typedef struct {
    const char *key;
    uint8_t bytes[FAKE_VALUE_MAX];
    size_t len;
    bool read_fails;
} fake_entry_t;

// In-memory stand-in for the NVS adapter
typedef struct {
    fake_entry_t entries[FAKE_ENTRY_COUNT];
    size_t count;
} fake_store_t;

static fake_store_t s_store;
static settings_core_t s_core;

static fake_entry_t *fake_find(fake_store_t *store, const char *key)
{
    for (size_t i = 0; i < store->count; i++) {
        if (strcmp(store->entries[i].key, key) == 0) {
            return &store->entries[i];
        }
    }
    return NULL;
}

static settings_io_status_t fake_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len)
{
    fake_entry_t *entry = fake_find(ctx, key);
    if (entry == NULL) {
        return SETTINGS_IO_NOT_FOUND;
    }
    if (entry->read_fails || entry->len > cap) {
        return SETTINGS_IO_ERROR;
    }
    memcpy(buf, entry->bytes, entry->len);
    *len = entry->len;
    return SETTINGS_IO_OK;
}

static settings_io_status_t fake_blob_set(void *ctx, const char *key, const void *buf, size_t len)
{
    fake_store_t *store = ctx;
    fake_entry_t *entry = fake_find(store, key);
    if (entry == NULL) {
        entry = &store->entries[store->count++];
        entry->key = key;
    }
    memcpy(entry->bytes, buf, len);
    entry->len = len;
    return SETTINGS_IO_OK;
}

static void store_put(const char *key, const void *bytes, size_t len)
{
    fake_blob_set(&s_store, key, bytes, len);
}

static void load_core(void)
{
    const settings_io_t io = {.blob_get = fake_blob_get, .blob_set = fake_blob_set, .ctx = &s_store};
    settings_core_load(&s_core, &io);
}

static treadlink_config_t sta_config(void)
{
    treadlink_config_t config;
    config_model_defaults(&config);
    config.wifi_mode = 1;
    strcpy(config.wifi_ssid, "dom");
    return config;
}

// Blob of a newer firmware: the known layout followed by fields this firmware does not know
static void store_put_config_with_tail(uint8_t *blob, size_t blob_len)
{
    treadlink_config_t config = sta_config();
    memset(blob, 0xAA, blob_len);
    memcpy(blob, &config, sizeof(config));
    store_put(SETTINGS_KEY_CONFIG, blob, blob_len);
}

static void assert_config_is_default(void)
{
    treadlink_config_t defaults;
    config_model_defaults(&defaults);
    TEST_ASSERT_EQUAL_MEMORY(&defaults, &s_core.config, sizeof(defaults));
}

void setUp(void)
{
    memset(&s_store, 0, sizeof(s_store));
    memset(&s_core, 0xa5, sizeof(s_core));
}

void tearDown(void) {}

static void test_load_empty_store_gives_defaults(void)
{
    load_core();

    assert_config_is_default();
    TEST_ASSERT_EQUAL_STRING("", s_core.ota_token);
}

static void test_load_current_blob_keeps_fields(void)
{
    treadlink_config_t config = sta_config();
    config.speed_max_kmh = 12.5f;
    store_put(SETTINGS_KEY_CONFIG, &config, sizeof(config));

    load_core();

    TEST_ASSERT_EQUAL_UINT8(1, s_core.config.wifi_mode);
    TEST_ASSERT_EQUAL_STRING("dom", s_core.config.wifi_ssid);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 12.5f, s_core.config.speed_max_kmh);
}

static void test_load_v1_blob_migrates(void)
{
    treadlink_config_v1_t blob;
    memset(&blob, 0, sizeof(blob));
    strcpy(blob.wifi_ssid, "dom");
    TEST_ASSERT_EQUAL_size_t(160, sizeof(blob));
    store_put(SETTINGS_KEY_CONFIG, &blob, sizeof(blob));

    load_core();

    TEST_ASSERT_EQUAL_STRING("dom", s_core.config.wifi_ssid);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, s_core.config.speed_max_kmh);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 1.6f, s_core.config.speed_min_kmh);
    TEST_ASSERT_EQUAL_UINT8(175, s_core.config.hr_max_bpm);
}

static void test_load_longer_blob_keeps_known_fields(void)
{
    uint8_t blob[sizeof(treadlink_config_t) + 16];
    store_put_config_with_tail(blob, sizeof(blob));

    load_core();

    TEST_ASSERT_EQUAL_UINT8(1, s_core.config.wifi_mode);
    TEST_ASSERT_EQUAL_STRING("dom", s_core.config.wifi_ssid);
}

static void test_load_blob_at_max_size_keeps_known_fields(void)
{
    uint8_t blob[512];
    store_put_config_with_tail(blob, sizeof(blob));

    load_core();

    TEST_ASSERT_EQUAL_STRING("dom", s_core.config.wifi_ssid);
}

static void test_load_blob_over_max_gives_defaults(void)
{
    uint8_t blob[513];
    store_put_config_with_tail(blob, sizeof(blob));

    load_core();

    assert_config_is_default();
}

static void test_load_read_error_gives_defaults(void)
{
    treadlink_config_t config = sta_config();
    store_put(SETTINGS_KEY_CONFIG, &config, sizeof(config));
    s_store.entries[0].read_fails = true;

    load_core();

    assert_config_is_default();
}

static void test_load_reads_ota_token(void)
{
    const char token[] = "secret-token";
    store_put(SETTINGS_KEY_OTA_TOKEN, token, sizeof(token));

    load_core();

    TEST_ASSERT_EQUAL_STRING("secret-token", s_core.ota_token);
}

static void test_ota_disabled_without_token(void)
{
    load_core();

    TEST_ASSERT_FALSE(settings_core_ota_enabled(&s_core));
    TEST_ASSERT_FALSE(settings_core_ota_token_matches(&s_core, ""));
}

static void test_ota_token_matches_stored(void)
{
    const char token[] = "secret-token";
    store_put(SETTINGS_KEY_OTA_TOKEN, token, sizeof(token));

    load_core();

    TEST_ASSERT_TRUE(settings_core_ota_enabled(&s_core));
    TEST_ASSERT_TRUE(settings_core_ota_token_matches(&s_core, "secret-token"));
    TEST_ASSERT_FALSE(settings_core_ota_token_matches(&s_core, "secret-tokeN"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_load_empty_store_gives_defaults);
    RUN_TEST(test_load_current_blob_keeps_fields);
    RUN_TEST(test_load_v1_blob_migrates);
    RUN_TEST(test_load_longer_blob_keeps_known_fields);
    RUN_TEST(test_load_blob_at_max_size_keeps_known_fields);
    RUN_TEST(test_load_blob_over_max_gives_defaults);
    RUN_TEST(test_load_read_error_gives_defaults);
    RUN_TEST(test_load_reads_ota_token);
    RUN_TEST(test_ota_disabled_without_token);
    RUN_TEST(test_ota_token_matches_stored);
    return UNITY_END();
}
