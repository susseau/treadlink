#include "settings.h"
#include "settings_core.h"
#include "nvs_blob.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdio.h>

static const char *TAG = "settings";

static SemaphoreHandle_t s_mutex;
static settings_core_t s_core;
static settings_subscribers_t s_subscribers;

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
    bool has_slot = settings_subscribers_add(&s_subscribers, cb);
    xSemaphoreGive(s_mutex);
    return has_slot ? ESP_OK : ESP_ERR_NO_MEM;
}

settings_result_t settings_apply(const settings_update_t *update, bool workout_active)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    settings_result_t result = settings_core_apply(&s_core, update, workout_active);
    treadlink_config_t config = s_core.config;
    settings_subscribers_t subscribers = s_subscribers;
    xSemaphoreGive(s_mutex);

    if (result.restore_failed) {
        ESP_LOGE(TAG, "config restore failed after token save error");
    }
    // Outside the lock: a subscriber may call settings_get
    settings_subscribers_notify(&subscribers, result.status, &config);
    return result;
}

settings_status_t settings_save_treadmill(const settings_treadmill_t *treadmill)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    settings_status_t status = settings_core_save_treadmill(&s_core, treadmill);
    treadlink_config_t config = s_core.config;
    settings_subscribers_t subscribers = s_subscribers;
    xSemaphoreGive(s_mutex);

    // Outside the lock: a subscriber may call settings_get
    settings_subscribers_notify(&subscribers, status, &config);
    return status;
}

settings_status_t settings_save_garmin_url(const char *url)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    settings_status_t status = settings_core_save_garmin_url(&s_core, url);
    xSemaphoreGive(s_mutex);
    return status;
}

void settings_garmin_url(char *out, size_t size)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    snprintf(out, size, "%s", s_core.garmin_url);
    xSemaphoreGive(s_mutex);
}
