#include "config_api.h"
#include "api_json.h"
#include "http_api.h"
#include "event_log.h"
#include "workout_service.h"
#include "settings.h"
#include "cJSON.h"
#include <stdbool.h>

// Settings JSON from the panel incl. WiFi password and OTA token
#define SETTINGS_BODY_SIZE 768
#define GARMIN_URL_BODY_SIZE 256

static esp_err_t handler_config_get(httpd_req_t *req)
{
    treadlink_config_t config = settings_get();
    char garmin_url[GARMIN_URL_MAX_LEN + 1];
    settings_garmin_url(garmin_url, sizeof(garmin_url));
    return http_api_send_obj(req, "200 OK", api_json_config(&config, settings_ota_enabled(), garmin_url));
}

static esp_err_t send_result(httpd_req_t *req, settings_result_t result);

static esp_err_t handler_config_post(httpd_req_t *req)
{
    char buf[SETTINGS_BODY_SIZE];
    cJSON *json = http_api_receive_json(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    settings_update_t update;
    bool parsed = api_json_config_update(json, &update);
    cJSON_Delete(json);
    if (!parsed) {
        return http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_limits\"}");
    }
    return send_result(req, settings_apply(&update, !workout_service_is_idle()));
}

// A WiFi change takes effect only after a restart, so the device reboots after the response
static esp_err_t send_result(httpd_req_t *req, settings_result_t result)
{
    switch (result.status) {
    case SETTINGS_INVALID_LIMITS:
        return http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_limits\"}");
    case SETTINGS_INVALID_SETTINGS:
        return http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_settings\"}");
    case SETTINGS_INVALID_TOKEN:
        return http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_ota_token\"}");
    case SETTINGS_UNAUTHORIZED:
        return http_api_send(req, "401 Unauthorized", "{\"error\":\"invalid_token\"}");
    case SETTINGS_WORKOUT_ACTIVE:
        return http_api_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    case SETTINGS_SAVE_FAILED:
        return http_api_send(req, "500 Internal Server Error", "{\"error\":\"save_failed\"}");
    case SETTINGS_OK:
        break;
    }
    if (!result.wifi_changed) {
        event_log('I', "Config saved");
        return http_api_send(req, "200 OK", "{\"status\":\"saved\"}");
    }
    event_log('I', "WiFi config changed, restarting...");
    return http_api_send_restart(req, "{\"status\":\"saved\",\"restart\":true}");
}

static esp_err_t handler_garmin_url_post(httpd_req_t *req)
{
    char buf[GARMIN_URL_BODY_SIZE];
    cJSON *json = http_api_receive_json(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    // Saved straight from the JSON: a shorter buffer could cut a too long address into a valid one
    const cJSON *url = cJSON_GetObjectItem(json, "url");
    settings_status_t status = cJSON_IsString(url) ? settings_save_garmin_url(url->valuestring)
                                                   : SETTINGS_INVALID_SETTINGS;
    cJSON_Delete(json);
    return send_result(req, (settings_result_t){.status = status});
}

static const httpd_uri_t uri_config_get = {
    .uri = "/api/config", .method = HTTP_GET, .handler = handler_config_get
};
static const httpd_uri_t uri_config_post = {
    .uri = "/api/config", .method = HTTP_POST, .handler = handler_config_post
};
static const httpd_uri_t uri_garmin_url_post = {
    .uri = "/api/garmin-url", .method = HTTP_POST, .handler = handler_garmin_url_post
};

esp_err_t config_api_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_config_get, &uri_config_post, &uri_garmin_url_post,
    };
    return http_api_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}
