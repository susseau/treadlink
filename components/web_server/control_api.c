#include "control_api.h"
#include "api_json.h"
#include "http_json.h"
#include "http_routes.h"
#include "event_log.h"
#include "settings.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "speed_limits.h"
#include "cJSON.h"
#include <string.h>

#define MIN_INCLINE_PCT -5.0
#define MAX_INCLINE_PCT 15.0

static esp_err_t run_control_action(const cJSON *json);
static esp_err_t set_limited_speed(double requested_kmh);
static esp_err_t set_limited_incline(double requested_pct);

static esp_err_t handler_control(httpd_req_t *req)
{
    char buf[128];
    cJSON *json = http_json_receive(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    if (!ftms_client_has_control()) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"error\":\"no_control\",\"msg\":\"Treadmill control not available\"}");
        return ESP_OK;
    }

    esp_err_t err = run_control_action(json);
    cJSON_Delete(json);
    httpd_resp_set_type(req, "application/json");
    if (err == ESP_OK) {
        httpd_resp_sendstr(req, "{\"status\":\"ok\"}");
    } else {
        httpd_resp_sendstr(req, "{\"error\":\"command_failed\"}");
    }
    return ESP_OK;
}

// An unknown action or a missing value does nothing and counts as success
static esp_err_t run_control_action(const cJSON *json)
{
    const cJSON *action = cJSON_GetObjectItem(json, "action");
    if (!cJSON_IsString(action)) return ESP_OK;

    if (strcmp(action->valuestring, "set_speed") == 0) {
        const cJSON *val = cJSON_GetObjectItem(json, "speed_kmh");
        return cJSON_IsNumber(val) ? set_limited_speed(val->valuedouble) : ESP_OK;
    }
    if (strcmp(action->valuestring, "set_incline") == 0) {
        const cJSON *val = cJSON_GetObjectItem(json, "incline_pct");
        return cJSON_IsNumber(val) ? set_limited_incline(val->valuedouble) : ESP_OK;
    }
    if (strcmp(action->valuestring, "start") == 0) {
        esp_err_t err = ftms_cmd_start();
        event_log('I', "Treadmill start");
        return err;
    }
    if (strcmp(action->valuestring, "stop") == 0) {
        esp_err_t err = ftms_cmd_stop();
        event_log('I', "Treadmill stop");
        return err;
    }
    return ESP_OK;
}

static esp_err_t set_limited_speed(double requested_kmh)
{
    treadlink_config_t cfg = settings_get();
    float clamped = speed_limits_clamp_kmh((float)requested_kmh, cfg.speed_min_kmh, cfg.speed_max_kmh);
    return ftms_cmd_set_speed(clamped, CMDQ_NORMAL);
}

static esp_err_t set_limited_incline(double requested_pct)
{
    double clamped = requested_pct < MIN_INCLINE_PCT ? MIN_INCLINE_PCT
                   : (requested_pct > MAX_INCLINE_PCT ? MAX_INCLINE_PCT : requested_pct);
    return ftms_cmd_set_incline((int16_t)(clamped * 10.0));
}

static esp_err_t handler_control_status(httpd_req_t *req)
{
    cJSON *status = api_json_control_status(ftms_client_has_control(), ftms_client_is_connected());
    return http_json_send_obj(req, "200 OK", status);
}

static const httpd_uri_t uri_control = {
    .uri = "/api/control", .method = HTTP_POST, .handler = handler_control
};
static const httpd_uri_t uri_control_status = {
    .uri = "/api/control/status", .method = HTTP_GET, .handler = handler_control_status
};

esp_err_t control_api_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_control, &uri_control_status,
    };
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}
