#include "treadmill_api.h"
#include "api_json.h"
#include "http_json.h"
#include "http_routes.h"
#include "event_log.h"
#include "settings.h"
#include "ble_ftms_client.h"
#include "cJSON.h"
#include <string.h>

static treadmill_saved_cb_t s_on_saved;

static esp_err_t handler_scan(httpd_req_t *req)
{
    esp_err_t err = ftms_client_scan_start();
    if (err == ESP_OK) {
        event_log('I', "Scanning for FTMS treadmills...");
        return http_json_send(req, "200 OK", "{\"status\":\"scanning\"}");
    }
    if (err == ESP_ERR_INVALID_STATE) {
        event_log('W', "Scan refused: treadmill connected");
        return http_json_send(req, "409 Conflict", "{\"error\":\"treadmill_connected\"}");
    }
    event_log('E', "Scan start failed");
    return http_json_send(req, "500 Internal Server Error", "{\"error\":\"scan_failed\"}");
}

static esp_err_t handler_scan_results(httpd_req_t *req)
{
    uint8_t count = 0;
    const ftms_scan_result_t *results = ftms_client_get_scan_results(&count);

    // count never exceeds FTMS_MAX_SCAN_RESULTS, the scan stores no more
    api_scan_entry_t entries[FTMS_MAX_SCAN_RESULTS];
    for (uint8_t i = 0; i < count; i++) {
        memcpy(entries[i].addr, results[i].addr, sizeof(entries[i].addr));
        entries[i].addr_type = results[i].addr_type;
        entries[i].name = results[i].name;
        entries[i].rssi = results[i].rssi;
    }
    return http_json_send_obj(req, "200 OK", api_json_scan_results(entries, count));
}

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    char name[32];
} connect_request_t;

// false with the 400 body in *error_body when addr is missing or malformed
static bool read_connect_request(const cJSON *json, connect_request_t *request,
                                 const char **error_body)
{
    const cJSON *addr_item = cJSON_GetObjectItem(json, "addr");
    if (!cJSON_IsString(addr_item)) {
        *error_body = "{\"error\":\"missing_addr\"}";
        return false;
    }
    if (!config_model_parse_mac(addr_item->valuestring, request->addr)) {
        *error_body = "{\"error\":\"bad_addr\"}";
        return false;
    }

    const cJSON *type_item = cJSON_GetObjectItem(json, "addr_type");
    request->addr_type = cJSON_IsNumber(type_item) ? (uint8_t)type_item->valuedouble : 0;
    const cJSON *name_item = cJSON_GetObjectItem(json, "name");
    if (cJSON_IsString(name_item) && name_item->valuestring[0] != '\0') {
        strncpy(request->name, name_item->valuestring, sizeof(request->name) - 1);
    }
    return true;
}

// Saved for auto-connect after reboot and cached for the panel's status
static void save_treadmill(const connect_request_t *request)
{
    char addr_text[CONFIG_MAC_TEXT_SIZE];
    config_model_format_mac(request->addr, addr_text);
    const settings_treadmill_t treadmill = {
        .addr = addr_text, .addr_type = request->addr_type, .name = request->name};
    if (settings_save_treadmill(&treadmill) != SETTINGS_OK) {
        event_log('E', "Treadmill save failed");
    }

    s_on_saved(request->name, addr_text);
}

static esp_err_t start_connection(httpd_req_t *req, const connect_request_t *request)
{
    event_log('I', "Connecting to %s...", request->name[0] ? request->name : "treadmill");
    if (ftms_client_connect(request->addr, request->addr_type) == ESP_OK) {
        return http_json_send(req, "200 OK", "{\"status\":\"connecting\"}");
    }
    event_log('E', "Connect request failed");
    return http_json_send(req, "500 Internal Server Error", "{\"error\":\"connect_failed\"}");
}

static esp_err_t handler_connect(httpd_req_t *req)
{
    char buf[256];
    cJSON *json = http_json_receive(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    connect_request_t request = {0};
    const char *error_body = NULL;
    bool valid = read_connect_request(json, &request, &error_body);
    cJSON_Delete(json);
    if (!valid) return http_json_send(req, "400 Bad Request", error_body);

    save_treadmill(&request);
    return start_connection(req, &request);
}

static esp_err_t handler_disconnect(httpd_req_t *req)
{
    ftms_client_disconnect();
    event_log('I', "Disconnecting from treadmill");
    return http_json_send(req, "200 OK", "{\"status\":\"disconnecting\"}");
}

static esp_err_t handler_reconnect(httpd_req_t *req)
{
    if (ftms_client_reconnect_now() != ESP_OK) {
        return http_json_send(req, "409 Conflict", "{\"error\":\"not_reconnecting\"}");
    }
    event_log('I', "Reconnecting now");
    return http_json_send(req, "200 OK", "{\"status\":\"connecting\"}");
}

static const httpd_uri_t uri_scan = {
    .uri = "/api/scan", .method = HTTP_POST, .handler = handler_scan
};
static const httpd_uri_t uri_scan_results = {
    .uri = "/api/scan/results", .method = HTTP_GET, .handler = handler_scan_results
};
static const httpd_uri_t uri_connect = {
    .uri = "/api/connect", .method = HTTP_POST, .handler = handler_connect
};
static const httpd_uri_t uri_disconnect = {
    .uri = "/api/disconnect", .method = HTTP_POST, .handler = handler_disconnect
};
static const httpd_uri_t uri_reconnect = {
    .uri = "/api/reconnect", .method = HTTP_POST, .handler = handler_reconnect
};

esp_err_t treadmill_api_register(httpd_handle_t server, treadmill_saved_cb_t on_saved)
{
    s_on_saved = on_saved;
    static const httpd_uri_t *const routes[] = {
        &uri_scan, &uri_scan_results, &uri_connect, &uri_disconnect, &uri_reconnect,
    };
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}
