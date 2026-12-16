#include "config_store.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "config_store";
static const char *NVS_NAMESPACE = "treadlink";
static const char *NVS_KEY = "config";
// Kept apart from the config blob, so its layout and older firmware are unaffected
static const char *NVS_KEY_OTA_TOKEN = "ota_token";

esp_err_t config_store_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition issue, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

void config_store_defaults(treadlink_config_t *config)
{
    config_model_defaults(config);
}

esp_err_t config_store_load(treadlink_config_t *config)
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        ESP_LOGW(TAG, "No saved config, using defaults");
        config_store_defaults(config);
        return ESP_OK;
    }

    // The blob may come from older firmware with a shorter layout, so ask for its size first
    uint8_t blob[sizeof(treadlink_config_t)];
    size_t len = 0;
    bool blob_read = nvs_get_blob(handle, NVS_KEY, NULL, &len) == ESP_OK
        && len <= sizeof(blob)
        && nvs_get_blob(handle, NVS_KEY, blob, &len) == ESP_OK;
    nvs_close(handle);

    if (!blob_read || !config_model_from_blob(blob, len, config)) {
        ESP_LOGW(TAG, "Config read failed or size mismatch, using defaults");
        config_store_defaults(config);
    }
    return ESP_OK;
}

esp_err_t config_store_save(const treadlink_config_t *config)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_blob(handle, NVS_KEY, config, sizeof(*config));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Config saved");
    } else {
        ESP_LOGE(TAG, "Config save failed: %s", esp_err_to_name(err));
    }
    return err;
}

void config_store_load_ota_token(char *token, size_t size)
{
    token[0] = '\0';
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return;
    }
    size_t len = size;
    if (nvs_get_str(handle, NVS_KEY_OTA_TOKEN, token, &len) != ESP_OK) {
        token[0] = '\0';
    }
    nvs_close(handle);
}

esp_err_t config_store_save_ota_token(const char *token)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return err;
    }
    err = nvs_set_str(handle, NVS_KEY_OTA_TOKEN, token);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OTA token save failed: %s", esp_err_to_name(err));
    }
    return err;
}
