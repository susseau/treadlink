// Settings module on a fake NVS: saves and change notices; setUp resets the fake, nothing else to clean up.
// Run: pio test -e native -f test_settings_api
#include <stdio.h>
#include <string.h>
#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory
#include "../../components/settings/settings.c"
#include "../../components/settings/nvs_blob.c"

#define FLOAT_TOLERANCE 0.001f
#define FAKE_NVS_ENTRIES 4

typedef struct {
    char key[16];
    unsigned char value[SETTINGS_BLOB_MAX];
    size_t len;
} fake_nvs_entry_t;

static fake_nvs_entry_t s_nvs[FAKE_NVS_ENTRIES];
static size_t s_nvs_count;
static bool s_nvs_writes_fail;

static fake_nvs_entry_t *nvs_find(const char *key)
{
    for (size_t i = 0; i < s_nvs_count; i++) {
        if (strcmp(s_nvs[i].key, key) == 0) return &s_nvs[i];
    }
    return NULL;
}

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    (void)name;
    (void)mode;
    *handle = 1;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *buf, size_t *len)
{
    (void)handle;
    const fake_nvs_entry_t *entry = nvs_find(key);
    if (!entry) return ESP_ERR_NVS_NOT_FOUND;
    if (buf) memcpy(buf, entry->value, entry->len);
    *len = entry->len;
    return ESP_OK;
}

esp_err_t nvs_get_str(nvs_handle_t handle, const char *key, char *buf, size_t *len)
{
    return nvs_get_blob(handle, key, buf, len);
}

esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *buf, size_t len)
{
    (void)handle;
    if (s_nvs_writes_fail) return ESP_FAIL;
    fake_nvs_entry_t *entry = nvs_find(key);
    if (!entry) {
        TEST_ASSERT_LESS_THAN(FAKE_NVS_ENTRIES, s_nvs_count);
        entry = &s_nvs[s_nvs_count++];
        snprintf(entry->key, sizeof(entry->key), "%s", key);
    }
    TEST_ASSERT_LESS_OR_EQUAL(SETTINGS_BLOB_MAX, len);
    memcpy(entry->value, buf, len);
    entry->len = len;
    return ESP_OK;
}

esp_err_t nvs_set_str(nvs_handle_t handle, const char *key, const char *value)
{
    return nvs_set_blob(handle, key, value, strlen(value) + 1);
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    (void)handle;
    return ESP_OK;
}

void nvs_close(nvs_handle_t handle)
{
    (void)handle;
}

static int s_calls;
static treadlink_config_t s_notified;

static void record_change(const treadlink_config_t *config)
{
    s_calls++;
    s_notified = *config;
}

static void ignore_change(const treadlink_config_t *config)
{
    (void)config;
}

void setUp(void)
{
    s_nvs_count = 0;
    s_nvs_writes_fail = false;
    s_calls = 0;
    // settings.c keeps its subscribers for the whole boot; each test starts a fresh boot
    memset(&s_subscribers, 0, sizeof(s_subscribers));
    TEST_ASSERT_EQUAL_INT(ESP_OK, settings_init());
}

void tearDown(void)
{
}

static settings_update_t speed_max_update(float speed_max_kmh)
{
    settings_update_t update;
    memset(&update, 0, sizeof(update));
    update.has_speed_max_kmh = true;
    update.speed_max_kmh = speed_max_kmh;
    return update;
}

static settings_treadmill_t treadmill_named(const char *name)
{
    return (settings_treadmill_t){.addr = "AA:BB:CC:DD:EE:FF", .addr_type = 1, .name = name};
}

static void test_on_change_rejects_fifth_subscriber(void)
{
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT_EQUAL_INT(ESP_OK, settings_on_change(ignore_change));
    }

    TEST_ASSERT_EQUAL_INT(ESP_ERR_NO_MEM, settings_on_change(ignore_change));
}

static void test_apply_notifies_once_with_new_config(void)
{
    settings_on_change(record_change);
    settings_update_t update = speed_max_update(12.5f);

    settings_result_t result = settings_apply(&update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, result.status);
    TEST_ASSERT_EQUAL_INT(1, s_calls);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 12.5f, s_notified.speed_max_kmh);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 12.5f, settings_get().speed_max_kmh);
}

static void test_apply_rejected_notifies_nobody(void)
{
    settings_on_change(record_change);
    settings_update_t update = speed_max_update(999.0f);

    settings_result_t result = settings_apply(&update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_INVALID_LIMITS, result.status);
    TEST_ASSERT_EQUAL_INT(0, s_calls);
}

static void test_apply_save_failure_notifies_nobody(void)
{
    settings_on_change(record_change);
    settings_update_t update = speed_max_update(12.5f);
    s_nvs_writes_fail = true;

    settings_result_t result = settings_apply(&update, false);

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, result.status);
    TEST_ASSERT_EQUAL_INT(0, s_calls);
}

static void test_save_treadmill_notifies_once_with_new_config(void)
{
    settings_on_change(record_change);
    settings_treadmill_t treadmill = treadmill_named("Bieznia");

    settings_status_t status = settings_save_treadmill(&treadmill);

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    TEST_ASSERT_EQUAL_INT(1, s_calls);
    TEST_ASSERT_EQUAL_STRING("Bieznia", s_notified.treadmill_name);
}

static void test_save_treadmill_failure_notifies_nobody(void)
{
    settings_on_change(record_change);
    settings_treadmill_t treadmill = treadmill_named("Bieznia");
    s_nvs_writes_fail = true;

    settings_status_t status = settings_save_treadmill(&treadmill);

    TEST_ASSERT_EQUAL_INT(SETTINGS_SAVE_FAILED, status);
    TEST_ASSERT_EQUAL_INT(0, s_calls);
}

static void test_saved_garmin_url_is_returned(void)
{
    char url[GARMIN_URL_MAX_LEN + 1];

    settings_status_t status = settings_save_garmin_url("https://garmin.example.com");
    settings_garmin_url(url, sizeof(url));

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    TEST_ASSERT_EQUAL_STRING("https://garmin.example.com", url);
}

static void test_garmin_url_save_notifies_nobody(void)
{
    settings_on_change(record_change);

    settings_status_t status = settings_save_garmin_url("https://garmin.example.com");

    TEST_ASSERT_EQUAL_INT(SETTINGS_OK, status);
    TEST_ASSERT_EQUAL_INT(0, s_calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_on_change_rejects_fifth_subscriber);
    RUN_TEST(test_apply_notifies_once_with_new_config);
    RUN_TEST(test_apply_rejected_notifies_nobody);
    RUN_TEST(test_apply_save_failure_notifies_nobody);
    RUN_TEST(test_save_treadmill_notifies_once_with_new_config);
    RUN_TEST(test_save_treadmill_failure_notifies_nobody);
    RUN_TEST(test_saved_garmin_url_is_returned);
    RUN_TEST(test_garmin_url_save_notifies_nobody);
    return UNITY_END();
}
