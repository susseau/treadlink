#include "nvs_blob.h"
#include "nvs.h"
#include "esp_log.h"
#include <string.h>

// Same tag as settings.c: the log lines keep their look after the move
static const char *BLOB_LOG_TAG = "settings";
static const char *NVS_NAMESPACE = "treadlink";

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
    ESP_LOGE(BLOB_LOG_TAG, "NVS access to '%s' failed: %s", key, esp_err_to_name(err));
    return SETTINGS_IO_ERROR;
}

settings_io_status_t nvs_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len)
{
    (void)ctx; // NVS needs no context; the seam passes one for the test fake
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
        ESP_LOGE(BLOB_LOG_TAG, "'%s' has %u bytes, over the limit of %u", key, (unsigned)stored_len, (unsigned)cap);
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

settings_io_status_t nvs_blob_set(void *ctx, const char *key, const void *buf, size_t len)
{
    (void)ctx; // NVS needs no context; the seam passes one for the test fake
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(BLOB_LOG_TAG, "NVS open failed: %s", esp_err_to_name(err));
        return SETTINGS_IO_ERROR;
    }

    err = is_string_key(key) ? nvs_set_str(handle, key, buf) : nvs_set_blob(handle, key, buf, len);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(BLOB_LOG_TAG, "Saving '%s' failed: %s", key, esp_err_to_name(err));
        return SETTINGS_IO_ERROR;
    }
    return SETTINGS_IO_OK;
}
