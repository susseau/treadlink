#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "hr_speed_memory.h"
#include "settings_core.h"

// The store is private to workout_service, a component that is not built natively
#include "../../components/workout_service/hr_speed_store.c"

#define FLOAT_TOLERANCE 0.001f
#define FAKE_VALUE_MAX 256
#define LOG_TEXT_SIZE 96

typedef struct {
    settings_io_status_t get_status;   // other than OK: every read answers with it
    settings_io_status_t set_status;
    bool has_value;
    uint8_t value[FAKE_VALUE_MAX];
    size_t value_length;
    int set_count;
    char set_key[16];
    size_t set_length;
} fake_nvs_t;

static fake_nvs_t s_nvs;
static int s_log_count;
static int s_warning_count;
static char s_log_level;
static char s_log_text[LOG_TEXT_SIZE];

static settings_io_status_t fake_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len)
{
    fake_nvs_t *nvs = ctx;
    TEST_ASSERT_EQUAL_STRING("hr_speed", key);
    if (nvs->get_status != SETTINGS_IO_OK) return nvs->get_status;
    if (!nvs->has_value) return SETTINGS_IO_NOT_FOUND;
    if (nvs->value_length > cap) return SETTINGS_IO_ERROR;
    memcpy(buf, nvs->value, nvs->value_length);
    *len = nvs->value_length;
    return SETTINGS_IO_OK;
}

static settings_io_status_t fake_blob_set(void *ctx, const char *key, const void *buf, size_t len)
{
    fake_nvs_t *nvs = ctx;
    nvs->set_count++;
    snprintf(nvs->set_key, sizeof(nvs->set_key), "%s", key);
    nvs->set_length = len;
    if (nvs->set_status != SETTINGS_IO_OK) return nvs->set_status;
    TEST_ASSERT_LESS_OR_EQUAL(FAKE_VALUE_MAX, len);
    memcpy(nvs->value, buf, len);
    nvs->value_length = len;
    nvs->has_value = true;
    return SETTINGS_IO_OK;
}

static void fake_log(char level, const char *text, void *ctx)
{
    (void)ctx;
    s_log_count++;
    if (level == 'W') s_warning_count++;
    s_log_level = level;
    snprintf(s_log_text, sizeof(s_log_text), "%s", text);
}

static const hr_speed_store_t STORE = {
    .io = { .blob_get = fake_blob_get, .blob_set = fake_blob_set, .ctx = &s_nvs },
    .log = fake_log,
};

void setUp(void)
{
    memset(&s_nvs, 0, sizeof(s_nvs));
    s_nvs.get_status = SETTINGS_IO_OK;
    s_nvs.set_status = SETTINGS_IO_OK;
    s_log_count = 0;
    s_warning_count = 0;
}

void tearDown(void) {}

static hr_speed_memory_t memory_with_two_points(void)
{
    hr_speed_memory_t memory = { 0 };
    hr_speed_memory_put(&memory, (speed_point_t){ .hr_bpm = 137.4f, .speed_kmh = 8.25f });
    hr_speed_memory_put(&memory, (speed_point_t){ .hr_bpm = 143.0f, .speed_kmh = 9.5f });
    return memory;
}

static void assert_found(const hr_speed_memory_t *memory, float hr_bpm, float speed_kmh)
{
    speed_point_t point = { 0 };
    TEST_ASSERT_TRUE(hr_speed_memory_find(memory, hr_bpm, &point));
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, hr_bpm, point.hr_bpm);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, speed_kmh, point.speed_kmh);
}

// Centers 20 bpm apart reach 10 bpm each way, so together they see every slot
static void assert_empty(const hr_speed_memory_t *memory)
{
    for (int center_bpm = 5; center_bpm <= 265; center_bpm += 20) {
        speed_point_t point = { 0 };
        TEST_ASSERT_FALSE(hr_speed_memory_find(memory, (float)center_bpm, &point));
    }
}

static void store_valid_value(void)
{
    hr_speed_memory_t memory = memory_with_two_points();
    hr_speed_memory_encode(&memory, s_nvs.value);
    s_nvs.value_length = HR_SPEED_MEMORY_BLOB_SIZE;
    s_nvs.has_value = true;
}

// The memory holds points before the read, so an untouched memory fails too
static void assert_load_gives_empty_memory(void)
{
    hr_speed_memory_t memory = memory_with_two_points();

    hr_speed_store_load(&STORE, &memory);

    assert_empty(&memory);
    TEST_ASSERT_EQUAL_INT(0, s_nvs.set_count);
    TEST_ASSERT_EQUAL_INT(0, s_warning_count);
}

static void test_missing_key_gives_empty_memory(void)
{
    assert_load_gives_empty_memory();
}

static void test_read_error_gives_empty_memory(void)
{
    store_valid_value();
    s_nvs.get_status = SETTINGS_IO_ERROR;

    assert_load_gives_empty_memory();
}

static void test_damaged_value_gives_empty_memory(void)
{
    store_valid_value();
    s_nvs.value[0] = 2;   // unknown version

    assert_load_gives_empty_memory();
}

static void test_saved_memory_is_loaded_back(void)
{
    hr_speed_memory_t saved = memory_with_two_points();

    hr_speed_store_save(&STORE, &saved);

    TEST_ASSERT_EQUAL_INT(1, s_nvs.set_count);
    TEST_ASSERT_EQUAL_STRING("hr_speed", s_nvs.set_key);
    TEST_ASSERT_EQUAL_size_t(209, s_nvs.set_length);

    hr_speed_memory_t loaded = { 0 };
    hr_speed_store_load(&STORE, &loaded);

    assert_found(&loaded, 137.4f, 8.25f);
    assert_found(&loaded, 143.0f, 9.5f);
    TEST_ASSERT_EQUAL_INT(0, s_log_count);
}

static void test_failed_save_is_logged_once(void)
{
    hr_speed_memory_t memory = memory_with_two_points();
    s_nvs.set_status = SETTINGS_IO_ERROR;

    hr_speed_store_save(&STORE, &memory);

    TEST_ASSERT_EQUAL_INT(1, s_nvs.set_count);
    TEST_ASSERT_EQUAL_INT(1, s_log_count);
    TEST_ASSERT_EQUAL_CHAR('W', s_log_level);
    TEST_ASSERT_EQUAL_STRING("Nie zapisano pamięci prędkości", s_log_text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_missing_key_gives_empty_memory);
    RUN_TEST(test_read_error_gives_empty_memory);
    RUN_TEST(test_damaged_value_gives_empty_memory);
    RUN_TEST(test_saved_memory_is_loaded_back);
    RUN_TEST(test_failed_save_is_logged_once);
    return UNITY_END();
}
