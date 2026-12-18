#include "settings.h"
#include "settings_core.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "settings";
static const char *NVS_NAMESPACE = "treadlink";

static SemaphoreHandle_t s_mutex;
static settings_core_t s_core;
static settings_change_cb_t s_subscribers[SETTINGS_MAX_SUBSCRIBERS];
static size_t s_subscriber_count;

static settings_io_status_t nvs_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len);
static settings_io_status_t nvs_blob_set(void *ctx, const char *key, const void *buf, size_t len);
static void notify_subscribers(const treadlink_config_t *config, size_t subscriber_count);

esp_err_t settings_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition issue, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        return err;
    }

    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const settings_io_t io = {.blob_get = nvs_blob_get, .blob_set = nvs_blob_set, .ctx = NULL};
    settings_core_load(&s_core, &io);
    return ESP_OK;
}

treadlink_config_t settings_get(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    treadlink_config_t config = s_core.config;
    xSemaphoreGive(s_mutex);
    return config;
}

bool settings_ota_enabled(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool enabled = settings_core_ota_enabled(&s_core);
    xSemaphoreGive(s_mutex);
    return enabled;
}

bool settings_ota_token_matches(const char *given)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool matches = settings_core_ota_token_matches(&s_core, given);
    xSemaphoreGive(s_mutex);
    return matches;
}

esp_err_t settings_on_change(settings_change_cb_t cb)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool has_slot = s_subscriber_count < SETTINGS_MAX_SUBSCRIBERS;
    if (has_slot) {
        s_subscribers[s_subscriber_count++] = cb;
    }
    xSemaphoreGive(s_mutex);
    return has_slot ? ESP_OK : ESP_ERR_NO_MEM;
}

settings_result_t settings_apply(const settings_update_t *update, bool workout_active)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    settings_result_t result = settings_core_apply(&s_core, update, workout_active);
    treadlink_config_t config = s_core.config;
    size_t subscriber_count = s_subscriber_count;
    xSemaphoreGive(s_mutex);

    if (result.restore_failed) {
        ESP_LOGE(TAG, "config restore failed after token save error");
    }
    if (result.status != SETTINGS_OK) {
        return result;
    }
    notify_subscribers(&config, subscriber_count);
    return result;
}

settings_status_t settings_save_treadmill(const settings_treadmill_t *treadmill)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    settings_status_t status = settings_core_save_treadmill(&s_core, treadmill);
    treadlink_config_t config = s_core.config;
    size_t subscriber_count = s_subscriber_count;
    xSemaphoreGive(s_mutex);

    if (status != SETTINGS_OK) {
        return status;
    }
    notify_subscribers(&config, subscriber_count);
    return status;
}

// Called outside the lock: a subscriber may call settings_get
static void notify_subscribers(const treadlink_config_t *config, size_t subscriber_count)
{
    for (size_t i = 0; i < subscriber_count; i++) {
        s_subscribers[i](config);
    }
}

// The token was saved as an NVS string by earlier firmware, so it keeps that entry type
static bool is_string_key(const char *key)
{
    return strcmp(key, SETTINGS_KEY_OTA_TOKEN) == 0;
}

static esp_err_t nvs_value_get(nvs_handle_t handle, const char *key, void *buf, size_t *len)
{
    return is_string_key(key) ? nvs_get_str(handle, key, buf, len) : nvs_get_blob(handle, key, buf, len);
}

static settings_io_status_t io_status_from(esp_err_t err, const char *key)
{
    if (err == ESP_OK) return SETTINGS_IO_OK;
    if (err == ESP_ERR_NVS_NOT_FOUND) return SETTINGS_IO_NOT_FOUND;
    ESP_LOGE(TAG, "NVS access to '%s' failed: %s", key, esp_err_to_name(err));
    return SETTINGS_IO_ERROR;
}

static settings_io_status_t nvs_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len)
{
    nvs_handle_t handle;
    // A missing namespace (nothing saved yet) is reported as ESP_ERR_NVS_NOT_FOUND
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return io_status_from(err, key);
    }

    // The value may come from other firmware with another size, so ask for the size first
    size_t stored_len = 0;
    err = nvs_value_get(handle, key, NULL, &stored_len);
    if (err == ESP_OK && stored_len > cap) {
        ESP_LOGE(TAG, "'%s' has %u bytes, over the limit of %u", key, (unsigned)stored_len, (unsigned)cap);
        nvs_close(handle);
        return SETTINGS_IO_ERROR;
    }
    if (err == ESP_OK) {
        err = nvs_value_get(handle, key, buf, &stored_len);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        *len = stored_len;
    }
    return io_status_from(err, key);
}

static settings_io_status_t nvs_blob_set(void *ctx, const char *key, const void *buf, size_t len)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return SETTINGS_IO_ERROR;
    }

    err = is_string_key(key) ? nvs_set_str(handle, key, buf) : nvs_set_blob(handle, key, buf, len);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Saving '%s' failed: %s", key, esp_err_to_name(err));
        return SETTINGS_IO_ERROR;
    }
    return SETTINGS_IO_OK;
}
