#include "control_api.h"
#include "api_json.h"
#include "http_json.h"
#include "http_routes.h"
#include "event_log.h"
#include "settings.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "treadmill_limits.h"
#include "cJSON.h"
#include <math.h>

static control_request_t decide_request(const cJSON *json);
static control_command_t read_command(const cJSON *json);
static double read_number(const cJSON *json, const char *name);
static esp_err_t send_request(const control_request_t *request);

static esp_err_t handler_control(httpd_req_t *req)
{
    char buf[128];
    cJSON *json = http_json_receive(req, buf, sizeof(buf));
    if (!json) return ESP_OK;
    control_request_t request = decide_request(json);
    cJSON_Delete(json);

    if (request.kind == CONTROL_INVALID) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_command\"}");
    }
    if (!ftms_cmd_has_control()) {
        return http_json_send(req, "409 Conflict",
                              "{\"error\":\"no_control\",\"msg\":\"Treadmill control not available\"}");
    }
    if (send_request(&request) != ESP_OK) {
        return http_json_send(req, "409 Conflict", "{\"error\":\"command_failed\"}");
    }
    return http_json_send(req, "200 OK", "{\"status\":\"ok\"}");
}

static control_request_t decide_request(const cJSON *json)
{
    treadlink_config_t cfg = settings_get();
    treadmill_speed_limits_t limits = {.speed_min_kmh = cfg.speed_min_kmh, .speed_max_kmh = cfg.speed_max_kmh};
    control_command_t command = read_command(json);
    return treadmill_control_decide(&command, &limits);
}

// The action points into json, so the command is valid only as long as json is
static control_command_t read_command(const cJSON *json)
{
    return (control_command_t){
        .action = cJSON_GetStringValue(cJSON_GetObjectItem(json, "action")),
        .speed_kmh = read_number(json, "speed_kmh"),
        .incline_pct = read_number(json, "incline_pct"),
    };
}

static double read_number(const cJSON *json, const char *name)
{
    const cJSON *item = cJSON_GetObjectItem(json, name);
    return cJSON_IsNumber(item) ? item->valuedouble : NAN;
}

static esp_err_t send_request(const control_request_t *request)
{
    esp_err_t err = ESP_OK;
    switch (request->kind) {
    case CONTROL_SET_SPEED:
        return ftms_cmd_set_speed(request->speed_kmh, CMDQ_NORMAL);
    case CONTROL_SET_INCLINE:
        return ftms_cmd_set_incline(request->incline_01pct);
    case CONTROL_START:
        err = ftms_cmd_start();
        event_log('I', "Treadmill start");
        return err;
    case CONTROL_STOP:
        err = ftms_cmd_stop();
        event_log('I', "Treadmill stop");
        return err;
    case CONTROL_INVALID:
        break;
    }
    return ESP_FAIL;
}

static esp_err_t handler_control_status(httpd_req_t *req)
{
    cJSON *status = api_json_control_status(ftms_cmd_has_control(), ftms_client_is_connected());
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
