#include "config_api.h"
#include "http_json.h"
#include "web_log.h"
#include "web_server.h"
#include "workout_service.h"
#include "config_store.h"
#include "config_model.h"
#include "telemetry_service.h"
#include "cJSON.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// Settings JSON from the panel incl. WiFi password and OTA token
#define SETTINGS_BODY_SIZE 768

static esp_err_t handler_config_get(httpd_req_t *req)
{
    treadlink_config_t config;
    config_store_load(&config);
    char ota_token[OTA_TOKEN_MAX_LEN + 1];
    config_store_load_ota_token(ota_token, sizeof(ota_token));

    char name_esc[64], ssid_esc[68];
    web_log_json_escape(name_esc, sizeof(name_esc), config.treadmill_name);
    web_log_json_escape(ssid_esc, sizeof(ssid_esc), config.wifi_ssid);

    char buf[512];
    int len = snprintf(buf, sizeof(buf),
        "{\"treadmill_addr\":\"%s\",\"treadmill_name\":\"%s\","
        "\"auto_connect\":%s,\"cadence_factor\":%.2f,"
        "\"cadence_offset\":%.1f,\"speed_is_mph\":%s,"
        "\"wifi_mode\":%u,\"wifi_ssid\":\"%s\","
        "\"speed_max_kmh\":%.1f,\"speed_min_kmh\":%.1f,\"hr_max_bpm\":%u,\"ota_token_set\":%s}",
        config.treadmill_addr, name_esc,
        config.auto_connect ? "true" : "false",
        (double)config.cadence_factor,
        (double)config.cadence_offset,
        config.speed_is_mph ? "true" : "false",
        (unsigned)config.wifi_mode, ssid_esc,
        (double)config.speed_max_kmh,
        (double)config.speed_min_kmh,
        (unsigned)config.hr_max_bpm,
        ota_token[0] != '\0' ? "true" : "false");

    if (len < 0 || len >= (int)sizeof(buf)) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"config_overflow\"}");
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, len);
    return ESP_OK;
}

typedef struct {
    float speed_max_kmh;
    float speed_min_kmh;
    int hr_max_bpm;
} posted_limits_t;

// Starts from the stored limits; false when a posted limit is not a number
// or hr_max_bpm is not an integer.
static bool read_posted_limits(const cJSON *json, const treadlink_config_t *stored, posted_limits_t *limits)
{
    limits->speed_max_kmh = stored->speed_max_kmh;
    limits->speed_min_kmh = stored->speed_min_kmh;
    limits->hr_max_bpm = stored->hr_max_bpm;

    const cJSON *item;
    if ((item = cJSON_GetObjectItem(json, "speed_max_kmh"))) {
        if (!cJSON_IsNumber(item)) return false;
        limits->speed_max_kmh = (float)item->valuedouble;
    }
    if ((item = cJSON_GetObjectItem(json, "speed_min_kmh"))) {
        if (!cJSON_IsNumber(item)) return false;
        limits->speed_min_kmh = (float)item->valuedouble;
    }
    if ((item = cJSON_GetObjectItem(json, "hr_max_bpm"))) {
        if (!http_json_is_integer(item)) return false;
        limits->hr_max_bpm = item->valueint;
    }
    return true;
}

static bool merge_posted_limits(const cJSON *json, treadlink_config_t *config);
static void merge_posted_settings(const cJSON *json, treadlink_config_t *config);
static bool is_wifi_changed(const treadlink_config_t *stored, const treadlink_config_t *config);
static esp_err_t save_config(httpd_req_t *req, const treadlink_config_t *config, bool wifi_changed);

// "" for a missing or non-string field
static const char *posted_string(const cJSON *json, const char *key)
{
    const cJSON *item = cJSON_GetObjectItem(json, key);
    return cJSON_IsString(item) ? item->valuestring : "";
}

// Copies the token to save into token ("" turns OTA off); checked before anything is saved
static config_model_ota_token_change_t read_ota_token_change(const cJSON *json, char *token, size_t size)
{
    char stored[OTA_TOKEN_MAX_LEN + 1];
    config_store_load_ota_token(stored, sizeof(stored));
    const char *posted = posted_string(json, "ota_token");
    config_model_ota_token_change_t change = config_model_ota_token_change(
        stored, posted_string(json, "ota_token_current"), posted,
        cJSON_IsTrue(cJSON_GetObjectItem(json, "ota_disable")));
    snprintf(token, size, "%s", change == OTA_TOKEN_SET ? posted : "");
    return change;
}

static esp_err_t handler_config_post(httpd_req_t *req)
{
    char buf[SETTINGS_BODY_SIZE];
    cJSON *json = http_json_receive(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    // Single NVS load: the stored copy is the base of the merge and the old values for diffs
    treadlink_config_t config;
    config_store_load(&config);
    const treadlink_config_t stored = config;

    // Limits and token are validated before anything is merged, so a rejected request saves nothing
    if (!merge_posted_limits(json, &config)) {
        cJSON_Delete(json);
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_limits\"}");
    }
    char ota_token[OTA_TOKEN_MAX_LEN + 1];
    config_model_ota_token_change_t token_change = read_ota_token_change(json, ota_token, sizeof(ota_token));
    if (token_change == OTA_TOKEN_INVALID) {
        cJSON_Delete(json);
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_ota_token\"}");
    }
    if (token_change == OTA_TOKEN_UNAUTHORIZED) {
        cJSON_Delete(json);
        return http_json_send(req, "401 Unauthorized", "{\"error\":\"invalid_token\"}");
    }
    // A running workout keeps the limits it started with
    if (!config_model_limits_equal(&stored, &config) && !workout_service_is_idle()) {
        cJSON_Delete(json);
        return http_json_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    }
    merge_posted_settings(json, &config);
    cJSON_Delete(json);
    config_model_sanitize(&config);

    // Saved before the config: a WiFi change restarts the device inside save_config
    bool token_changed = token_change == OTA_TOKEN_SET || token_change == OTA_TOKEN_CLEAR;
    if (token_changed && config_store_save_ota_token(ota_token) != ESP_OK) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"save_failed\"}");
    }
    return save_config(req, &config, is_wifi_changed(&stored, &config));
}

// false when a posted limit is malformed or the merged limits are out of range
static bool merge_posted_limits(const cJSON *json, treadlink_config_t *config)
{
    posted_limits_t limits;
    if (!read_posted_limits(json, config, &limits) ||
        !config_model_limits_valid(limits.speed_max_kmh, limits.speed_min_kmh, limits.hr_max_bpm)) {
        return false;
    }
    config->speed_max_kmh = limits.speed_max_kmh;
    config->speed_min_kmh = limits.speed_min_kmh;
    config->hr_max_bpm = (uint8_t)limits.hr_max_bpm;
    return true;
}

// Fields with a wrong type are ignored; an empty wifi_pass keeps the stored one
static void merge_posted_settings(const cJSON *json, treadlink_config_t *config)
{
    const cJSON *item;
    if ((item = cJSON_GetObjectItem(json, "cadence_factor")) && cJSON_IsNumber(item))
        config->cadence_factor = (float)item->valuedouble;
    if ((item = cJSON_GetObjectItem(json, "cadence_offset")) && cJSON_IsNumber(item))
        config->cadence_offset = (float)item->valuedouble;
    if ((item = cJSON_GetObjectItem(json, "wifi_mode")) && cJSON_IsNumber(item))
        config->wifi_mode = (uint8_t)item->valuedouble;
    if ((item = cJSON_GetObjectItem(json, "wifi_ssid")) && cJSON_IsString(item))
        strncpy(config->wifi_ssid, item->valuestring, sizeof(config->wifi_ssid) - 1);
    if ((item = cJSON_GetObjectItem(json, "wifi_pass")) && cJSON_IsString(item) && strlen(item->valuestring) > 0)
        strncpy(config->wifi_pass, item->valuestring, sizeof(config->wifi_pass) - 1);
    if ((item = cJSON_GetObjectItem(json, "auto_connect")) && cJSON_IsBool(item))
        config->auto_connect = cJSON_IsTrue(item);
    if ((item = cJSON_GetObjectItem(json, "speed_is_mph")) && cJSON_IsBool(item))
        config->speed_is_mph = cJSON_IsTrue(item);
}

static bool is_wifi_changed(const treadlink_config_t *stored, const treadlink_config_t *config)
{
    return stored->wifi_mode != config->wifi_mode ||
           strcmp(stored->wifi_ssid, config->wifi_ssid) != 0 ||
           strcmp(stored->wifi_pass, config->wifi_pass) != 0;
}

// A WiFi change takes effect only after a restart, so the device reboots after the response
static esp_err_t save_config(httpd_req_t *req, const treadlink_config_t *config, bool wifi_changed)
{
    if (config_store_save(config) != ESP_OK) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"save_failed\"}");
    }
    telemetry_service_set_config(config);

    if (!wifi_changed) {
        web_log('I', "Config saved");
        return http_json_send(req, "200 OK", "{\"status\":\"saved\"}");
    }
    web_log('I', "WiFi config changed, restarting...");
    return http_json_send_restart(req, "{\"status\":\"saved\",\"restart\":true}");
}

static const httpd_uri_t uri_config_get = {
    .uri = "/api/config", .method = HTTP_GET, .handler = handler_config_get
};
static const httpd_uri_t uri_config_post = {
    .uri = "/api/config", .method = HTTP_POST, .handler = handler_config_post
};

esp_err_t config_api_register(httpd_handle_t server)
{
    esp_err_t err = httpd_register_uri_handler(server, &uri_config_get);
    if (err != ESP_OK) {
        return err;
    }
    return httpd_register_uri_handler(server, &uri_config_post);
}
