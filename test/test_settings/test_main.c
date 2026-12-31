// Loading, merging and saving the settings on an in-memory store; setUp resets it, nothing else to clean up.
// Run: pio test -e native -f test_settings
#include <string.h>
#include <unity.h>
#include "settings_core.h"

#define FLOAT_TOLERANCE 0.001f
#define FAKE_ENTRY_COUNT 3
#define FAKE_VALUE_MAX 600
#define FAKE_WRITE_MAX 8
#define FAKE_FAILURE_MAX 2
#define TOKEN_64_CHARS "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

typedef struct {
    const char *key;
    uint8_t bytes[FAKE_VALUE_MAX];
    size_t len;
    bool read_fails;
} fake_entry_t;

// blob_set fails on the call-th write (from 1) of key
typedef struct {
    const char *key;
    int call;
} fake_failure_t;

// In-memory stand-in for the NVS adapter; logs every blob_set attempt
typedef struct {
    fake_entry_t entries[FAKE_ENTRY_COUNT];
    size_t count;
    const char *writes[FAKE_WRITE_MAX];
    size_t write_count;
    fake_failure_t failures[FAKE_FAILURE_MAX];
    size_t failure_count;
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

static void fake_write(fake_store_t *store, const char *key, const void *buf, size_t len)
{
    fake_entry_t *entry = fake_find(store, key);
    if (entry == NULL) {
        entry = &store->entries[store->count++];
        entry->key = key;
    }
    memcpy(entry->bytes, buf, len);
    entry->len = len;
}

static int fake_write_count_of(const fake_store_t *store, const char *key)
{
    int count = 0;
    for (size_t i = 0; i < store->write_count; i++) {
        count += strcmp(store->writes[i], key) == 0;
    }
    return count;
}

static bool fake_write_fails(const fake_store_t *store, const char *key)
{
    int call = fake_write_count_of(store, key);
    for (size_t i = 0; i < store->failure_count; i++) {
        if (strcmp(store->failures[i].key, key) == 0 && store->failures[i].call == call) {
            return true;
        }
    }
    return false;
}

static settings_io_status_t fake_blob_set(void *ctx, const char *key, const void *buf, size_t len)
{
    fake_store_t *store = ctx;
    store->writes[store->write_count++] = key;
    if (fake_write_fails(store, key)) {
        return SETTINGS_IO_ERROR;
    }
    fake_write(store, key, buf, len);
    return SETTINGS_IO_OK;
}

static void fail_write(const char *key, int call)
{
    s_store.failures[s_store.failure_count++] = (fake_failure_t){.key = key, .call = call};
}

// Seeds the store without logging a write
static void store_put(const char *key, const void *bytes, size_t len)
{
    fake_write(&s_store, key, bytes, len);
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

static void store_put_token(const char *token)
{
    store_put(SETTINGS_KEY_OTA_TOKEN, token, strlen(token) + 1);
}

// Base state of the apply cases: the default config blob loaded into RAM
static void load_default_config(void)
{
    treadlink_config_t config;
    config_model_defaults(&config);
    store_put(SETTINGS_KEY_CONFIG, &config, sizeof(config));
    load_core();
}

// What the next boot would read from the store
static settings_core_t reload_from_store(void)
{
    settings_core_t reloaded;
    const settings_io_t io = {.blob_get = fake_blob_get, .blob_set = fake_blob_set, .ctx = &s_store};
    settings_core_load(&reloaded, &io);
    return reloaded;
}

static settings_update_t empty_update(void)
{
    settings_update_t update;
    memset(&update, 0, sizeof(update));
    return update;
}

static void assert_ram_unchanged(const settings_core_t *before)
{
    TEST_ASSERT_EQUAL_MEMORY(&before->config, &s_core.config, sizeof(before->config));
    TEST_ASSERT_EQUAL_STRING(before->ota_token, s_core.ota_token);
}

static void assert_rejected_without_writes(settings_status_t expected, const settings_update_t *update)
{
    settings_core_t before = s_core;

    settings_result_t result = settings_core_apply(&s_core, update, false);

    TEST_ASSERT_EQUAL_INT(expected, result.status);
    TEST_ASSERT_EQUAL_size_t(0, s_store.write_count);
    assert_ram_unchanged(&before);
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

static void test_apply_empty_update_saves_and_keeps_config(void)
{
    load_default_config();
    settings_core_t before = s_core;
    settings_update_t update = empty_update();

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_FALSE(result.wifi_changed);
    TEST_ASSERT_EQUAL_size_t(1, s_store.write_count);
    assert_ram_unchanged(&before);
}

static void test_apply_merges_limits(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = 12.5f;
    update.has_hr_max_bpm = true;
    update.hr_max_bpm = 180;

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 12.5f, s_core.config.speed_max_kmh);
    TEST_ASSERT_EQUAL_UINT8(180, s_core.config.hr_max_bpm);
    settings_core_t reloaded = reload_from_store();
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 12.5f, reloaded.config.speed_max_kmh);
    TEST_ASSERT_EQUAL_UINT8(180, reloaded.config.hr_max_bpm);
}

static void test_apply_rejects_out_of_range_limit(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = 30.0f;

    assert_rejected_without_writes(SETTINGS_INVALID_LIMITS, &update);
}

// 376 would wrap to a valid 120 if it were narrowed to uint8_t before the check
static void test_apply_rejects_hr_max_above_uint8(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_hr_max_bpm = true;

    update.hr_max_bpm = 376;
    assert_rejected_without_writes(SETTINGS_INVALID_LIMITS, &update);
    update.hr_max_bpm = 221;
    assert_rejected_without_writes(SETTINGS_INVALID_LIMITS, &update);
}

static void test_apply_rejects_min_not_below_max(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_speed_min_kmh = true;
    update.speed_min_kmh = 8.0f;
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = 8.0f;

    assert_rejected_without_writes(SETTINGS_INVALID_LIMITS, &update);
}

static void test_apply_rejects_cadence_out_of_range(void)
{
    load_default_config();
    settings_update_t factor_update = empty_update();
    factor_update.has_cadence_factor = true;
    factor_update.cadence_factor = 10.5f;
    settings_update_t offset_update = empty_update();
    offset_update.has_cadence_offset = true;

    assert_rejected_without_writes(SETTINGS_INVALID_SETTINGS, &factor_update);
    offset_update.cadence_offset = -1.0f;
    assert_rejected_without_writes(SETTINGS_INVALID_SETTINGS, &offset_update);
    offset_update.cadence_offset = 251.0f;
    assert_rejected_without_writes(SETTINGS_INVALID_SETTINGS, &offset_update);
}

static void test_apply_accepts_cadence_edges(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_cadence_factor = true;
    update.cadence_factor = 10.0f;
    update.has_cadence_offset = true;
    update.cadence_offset = 250.0f;

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 10.0f, s_core.config.cadence_factor);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 250.0f, s_core.config.cadence_offset);
}

static void test_apply_rejects_wifi_mode_outside_0_1(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_wifi_mode = true;

    update.wifi_mode = 2;
    assert_rejected_without_writes(SETTINGS_INVALID_SETTINGS, &update);
    update.wifi_mode = -1;
    assert_rejected_without_writes(SETTINGS_INVALID_SETTINGS, &update);
}

static void test_apply_rejects_invalid_ota_token(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    strcpy(update.ota_token, "short");

    assert_rejected_without_writes(SETTINGS_INVALID_TOKEN, &update);
}

static void test_apply_rejects_too_long_ota_token(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    strcpy(update.ota_token, TOKEN_64_CHARS "x");

    assert_rejected_without_writes(SETTINGS_INVALID_TOKEN, &update);
}

// A truncated copy of the current token would match the stored one
static void test_apply_rejects_too_long_current_token(void)
{
    store_put_token(TOKEN_64_CHARS);
    load_default_config();
    settings_update_t update = empty_update();
    strcpy(update.ota_token_current, TOKEN_64_CHARS "x");
    strcpy(update.ota_token, "other-token");

    assert_rejected_without_writes(SETTINGS_UNAUTHORIZED, &update);
}

static void test_apply_rejects_token_change_without_current(void)
{
    store_put_token("secret-token");
    load_default_config();
    settings_update_t update = empty_update();
    strcpy(update.ota_token, "other-token");

    assert_rejected_without_writes(SETTINGS_UNAUTHORIZED, &update);
}

static void test_apply_blocks_limit_change_during_workout(void)
{
    load_default_config();
    settings_core_t before = s_core;
    settings_update_t update = empty_update();
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = 12.5f;

    settings_result_t result = settings_core_apply(&s_core, &update, true);

    TEST_ASSERT_EQUAL_INT(SETTINGS_WORKOUT_ACTIVE, result.status);
    TEST_ASSERT_EQUAL_size_t(0, s_store.write_count);
    assert_ram_unchanged(&before);
}

static void test_apply_allows_other_fields_during_workout(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    update.has_speed_is_mph = true;
    update.speed_is_mph = true;
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = 11.02f;

    settings_result_t result = settings_core_apply(&s_core, &update, true);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_TRUE(s_core.config.speed_is_mph);
}

static void test_apply_reports_wifi_change(void)
{
    treadlink_config_t config;
    config_model_defaults(&config);
    strcpy(config.wifi_pass, "haslo123");
    store_put(SETTINGS_KEY_CONFIG, &config, sizeof(config));
    load_core();
    settings_update_t wifi_update = empty_update();
    wifi_update.has_wifi_mode = true;
    wifi_update.wifi_mode = 1;
    wifi_update.has_wifi_ssid = true;
    strcpy(wifi_update.wifi_ssid, "dom");
    settings_update_t empty_pass_update = empty_update();
    empty_pass_update.has_wifi_pass = true;

    settings_result_t wifi_result = settings_core_apply(&s_core, &wifi_update, false);
    settings_result_t empty_pass_result = settings_core_apply(&s_core, &empty_pass_update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, wifi_result.status);
    TEST_ASSERT_TRUE(wifi_result.wifi_changed);
    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, empty_pass_result.status);
    TEST_ASSERT_FALSE(empty_pass_result.wifi_changed);
    TEST_ASSERT_EQUAL_STRING("haslo123", s_core.config.wifi_pass);
}

static void test_apply_saves_config_before_token(void)
{
    load_default_config();
    settings_update_t update = empty_update();
    strcpy(update.ota_token, "secret-token");

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_EQUAL_size_t(2, s_store.write_count);
    TEST_ASSERT_EQUAL_STRING(SETTINGS_KEY_CONFIG, s_store.writes[0]);
    TEST_ASSERT_EQUAL_STRING(SETTINGS_KEY_OTA_TOKEN, s_store.writes[1]);
    TEST_ASSERT_EQUAL_STRING("secret-token", s_core.ota_token);
}

static settings_update_t limit_and_token_update(void)
{
    settings_update_t update = empty_update();
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = 12.5f;
    strcpy(update.ota_token, "secret-token");
    return update;
}

static void test_apply_config_save_failure_changes_nothing(void)
{
    load_default_config();
    settings_core_t before = s_core;
    fail_write(SETTINGS_KEY_CONFIG, 1);
    settings_update_t update = limit_and_token_update();

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, result.status);
    TEST_ASSERT_EQUAL_STRING("", reload_from_store().ota_token);
    assert_ram_unchanged(&before);
}

static void test_apply_token_save_failure_restores_config(void)
{
    load_default_config();
    settings_core_t before = s_core;
    fail_write(SETTINGS_KEY_OTA_TOKEN, 1);
    settings_update_t update = limit_and_token_update();

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, result.status);
    TEST_ASSERT_FALSE(result.restore_failed);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, reload_from_store().config.speed_max_kmh);
    assert_ram_unchanged(&before);
}

static void test_apply_reports_failed_restore(void)
{
    load_default_config();
    settings_core_t before = s_core;
    fail_write(SETTINGS_KEY_OTA_TOKEN, 1);
    fail_write(SETTINGS_KEY_CONFIG, 2);
    settings_update_t update = limit_and_token_update();

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, result.status);
    TEST_ASSERT_TRUE(result.restore_failed);
    assert_ram_unchanged(&before);
}

static void test_apply_disable_ota_clears_token(void)
{
    store_put_token("secret-token");
    load_default_config();
    settings_update_t update = empty_update();
    update.ota_disable = true;
    strcpy(update.ota_token_current, "secret-token");

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_EQUAL_STRING("", reload_from_store().ota_token);
    TEST_ASSERT_FALSE(settings_core_ota_enabled(&s_core));
}

static settings_treadmill_t treadmill_input(const char *name)
{
    return (settings_treadmill_t){.addr = "AA:BB:CC:DD:EE:01", .addr_type = 1, .name = name};
}

static void test_save_treadmill_updates_ram_and_blob(void)
{
    load_default_config();
    settings_core_t before = s_core;
    settings_treadmill_t treadmill = treadmill_input("CENTR-T3");

    settings_status_t status = settings_core_save_treadmill(&s_core, &treadmill);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    treadlink_config_t stored = reload_from_store().config;
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:01", s_core.config.treadmill_addr);
    TEST_ASSERT_EQUAL_UINT8(1, s_core.config.treadmill_addr_type);
    TEST_ASSERT_EQUAL_STRING("CENTR-T3", s_core.config.treadmill_name);
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:01", stored.treadmill_addr);
    TEST_ASSERT_EQUAL_UINT8(1, stored.treadmill_addr_type);
    TEST_ASSERT_EQUAL_STRING("CENTR-T3", stored.treadmill_name);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, before.config.speed_max_kmh, stored.speed_max_kmh);
    TEST_ASSERT_EQUAL_UINT8(before.config.wifi_mode, stored.wifi_mode);
    TEST_ASSERT_EQUAL_STRING(before.config.wifi_ssid, stored.wifi_ssid);
}

static void test_save_treadmill_failure_keeps_ram(void)
{
    load_default_config();
    settings_core_t before = s_core;
    fail_write(SETTINGS_KEY_CONFIG, 1);
    settings_treadmill_t treadmill = treadmill_input("CENTR-T3");

    settings_status_t status = settings_core_save_treadmill(&s_core, &treadmill);

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, status);
    assert_ram_unchanged(&before);
}

static void test_save_treadmill_truncates_long_name(void)
{
    load_default_config();
    settings_treadmill_t treadmill = treadmill_input("0123456789012345678901234567890123456789");

    settings_status_t status = settings_core_save_treadmill(&s_core, &treadmill);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    TEST_ASSERT_EQUAL_STRING("0123456789012345678901234567890", s_core.config.treadmill_name);
    TEST_ASSERT_EQUAL_STRING("0123456789012345678901234567890", reload_from_store().config.treadmill_name);
}

static void test_load_unknown_wifi_mode_still_allows_other_changes(void)
{
    treadlink_config_t config = sta_config();
    config.wifi_mode = 7;
    store_put(SETTINGS_KEY_CONFIG, &config, sizeof(config));
    load_core();
    settings_update_t update = empty_update();
    update.has_auto_connect = true;
    update.auto_connect = true;

    settings_result_t result = settings_core_apply(&s_core, &update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_EQUAL_UINT8(1, s_core.config.wifi_mode);
    TEST_ASSERT_TRUE(reload_from_store().config.auto_connect);
}

static void test_garmin_url_survives_reload(void)
{
    treadlink_config_t config = sta_config();
    store_put(SETTINGS_KEY_CONFIG, &config, sizeof(config));
    store_put_token("secret-token");
    load_core();
    settings_core_t before = s_core;

    settings_status_t status = settings_core_save_garmin_url(&s_core, "https://garmin.example.com");

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    TEST_ASSERT_EQUAL_STRING("https://garmin.example.com", s_core.garmin_url);
    assert_ram_unchanged(&before);
    settings_core_t reloaded = reload_from_store();
    TEST_ASSERT_EQUAL_STRING("https://garmin.example.com", reloaded.garmin_url);
    TEST_ASSERT_EQUAL_MEMORY(&before.config, &reloaded.config, sizeof(before.config));
    TEST_ASSERT_EQUAL_STRING("secret-token", reloaded.ota_token);
}

static void test_missing_garmin_url_is_empty(void)
{
    load_default_config();

    TEST_ASSERT_EQUAL_STRING("", s_core.garmin_url);
}

static void test_empty_garmin_url_clears_the_address(void)
{
    load_default_config();
    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, settings_core_save_garmin_url(&s_core, "https://garmin.example.com"));

    settings_status_t status = settings_core_save_garmin_url(&s_core, "");

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    TEST_ASSERT_EQUAL_STRING("", s_core.garmin_url);
    TEST_ASSERT_EQUAL_STRING("", reload_from_store().garmin_url);
}

static void test_failed_garmin_url_save_keeps_the_old_one(void)
{
    load_default_config();
    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, settings_core_save_garmin_url(&s_core, "https://garmin.example.com"));
    fail_write(SETTINGS_KEY_GARMIN_URL, 2);

    settings_status_t status = settings_core_save_garmin_url(&s_core, "http://192.168.1.10:8080");

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, status);
    TEST_ASSERT_EQUAL_STRING("https://garmin.example.com", s_core.garmin_url);
}

static void test_invalid_garmin_url_is_not_saved(void)
{
    load_default_config();

    settings_status_t status = settings_core_save_garmin_url(&s_core, "ftp://a");

    TEST_ASSERT_EQUAL_INT(SETTINGS_INVALID_SETTINGS, status);
    TEST_ASSERT_EQUAL_size_t(0, s_store.write_count);
    TEST_ASSERT_EQUAL_STRING("", s_core.garmin_url);
}

static int s_first_calls;
static int s_second_calls;
static treadlink_config_t s_notified_config;

static void first_subscriber(const treadlink_config_t *config)
{
    s_first_calls++;
    s_notified_config = *config;
}

static void second_subscriber(const treadlink_config_t *config)
{
    (void)config;
    s_second_calls++;
}

static settings_subscribers_t two_subscribers(void)
{
    s_first_calls = 0;
    s_second_calls = 0;
    settings_subscribers_t subscribers = {0};
    settings_subscribers_add(&subscribers, first_subscriber);
    settings_subscribers_add(&subscribers, second_subscriber);
    return subscribers;
}

static void test_subscribers_add_rejects_fifth(void)
{
    settings_subscribers_t subscribers = {0};
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT_TRUE(settings_subscribers_add(&subscribers, second_subscriber));
    }

    TEST_ASSERT_FALSE(settings_subscribers_add(&subscribers, second_subscriber));
}

static void test_subscribers_notified_once_with_new_config(void)
{
    settings_subscribers_t subscribers = two_subscribers();
    treadlink_config_t config = sta_config();
    config.speed_max_kmh = 11.0f;

    settings_subscribers_notify(&subscribers, SETTINGS_OK, &config);

    TEST_ASSERT_EQUAL_INT(1, s_first_calls);
    TEST_ASSERT_EQUAL_INT(1, s_second_calls);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, s_notified_config.speed_max_kmh);
}

static void test_subscribers_not_notified_after_rejection(void)
{
    settings_subscribers_t subscribers = two_subscribers();
    treadlink_config_t config = sta_config();

    settings_subscribers_notify(&subscribers, SETTINGS_INVALID_LIMITS, &config);

    TEST_ASSERT_EQUAL_INT(0, s_first_calls + s_second_calls);
}

static void test_subscribers_not_notified_after_save_failure(void)
{
    settings_subscribers_t subscribers = two_subscribers();
    treadlink_config_t config = sta_config();

    settings_subscribers_notify(&subscribers, SETTINGS_SAVE_FAILED, &config);

    TEST_ASSERT_EQUAL_INT(0, s_first_calls + s_second_calls);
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
    RUN_TEST(test_apply_empty_update_saves_and_keeps_config);
    RUN_TEST(test_apply_merges_limits);
    RUN_TEST(test_apply_rejects_out_of_range_limit);
    RUN_TEST(test_apply_rejects_hr_max_above_uint8);
    RUN_TEST(test_apply_rejects_min_not_below_max);
    RUN_TEST(test_apply_rejects_cadence_out_of_range);
    RUN_TEST(test_apply_accepts_cadence_edges);
    RUN_TEST(test_apply_rejects_wifi_mode_outside_0_1);
    RUN_TEST(test_apply_rejects_invalid_ota_token);
    RUN_TEST(test_apply_rejects_too_long_ota_token);
    RUN_TEST(test_apply_rejects_too_long_current_token);
    RUN_TEST(test_apply_rejects_token_change_without_current);
    RUN_TEST(test_apply_blocks_limit_change_during_workout);
    RUN_TEST(test_apply_allows_other_fields_during_workout);
    RUN_TEST(test_apply_reports_wifi_change);
    RUN_TEST(test_apply_saves_config_before_token);
    RUN_TEST(test_apply_config_save_failure_changes_nothing);
    RUN_TEST(test_apply_token_save_failure_restores_config);
    RUN_TEST(test_apply_reports_failed_restore);
    RUN_TEST(test_apply_disable_ota_clears_token);
    RUN_TEST(test_save_treadmill_updates_ram_and_blob);
    RUN_TEST(test_save_treadmill_failure_keeps_ram);
    RUN_TEST(test_save_treadmill_truncates_long_name);
    RUN_TEST(test_load_unknown_wifi_mode_still_allows_other_changes);
    RUN_TEST(test_garmin_url_survives_reload);
    RUN_TEST(test_missing_garmin_url_is_empty);
    RUN_TEST(test_empty_garmin_url_clears_the_address);
    RUN_TEST(test_failed_garmin_url_save_keeps_the_old_one);
    RUN_TEST(test_invalid_garmin_url_is_not_saved);
    RUN_TEST(test_subscribers_add_rejects_fifth);
    RUN_TEST(test_subscribers_notified_once_with_new_config);
    RUN_TEST(test_subscribers_not_notified_after_rejection);
    RUN_TEST(test_subscribers_not_notified_after_save_failure);
    return UNITY_END();
}
