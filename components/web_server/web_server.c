#include "web_server.h"
#include "api_json.h"
#include "http_api.h"
#include "event_log.h"
#include "workout_api.h"
#include "treadmill_api.h"
#include "control_api.h"
#include "config_api.h"
#include "ota_api.h"
#include "pwa_assets.h"
#include "settings.h"
#include "telemetry_service.h"
#include "device_status_reader.h"
#include "wifi_manager.h"
#include "wifi_policy.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_app_desc.h"
#include "cJSON.h"
#include <stdlib.h>

static const char *TAG = "web_server";

static web_simulate_cb_t s_simulate_cb;

static esp_err_t handler_status(httpd_req_t *req)
{
    device_status_t device = device_status_read();
    treadlink_config_t config = settings_get();
    const api_status_t status = {
        .version = esp_app_get_description()->version,
        .treadmill_connected = device.treadmill == TREADMILL_LINK_CONNECTED,
        .garmin_connected = device.garmin_connected,
        .speed_kmh = device.sample.speed_kmh,
        .cadence_spm = device.sample.rsc.cadence_spm,
        .distance_m = device.sample.distance_m,
        .incline_pct = device.sample.incline_pct,
        .hr_bpm = device.sample.hr_bpm,
        .elapsed_s = device.sample.elapsed_s,
        .belt_stopped = device.sample.belt_stopped,
        .speed_is_mph = telemetry_service_is_mph(),
        .treadmill_name = config.treadmill_name,
        .treadmill_addr = config.treadmill_addr,
        .control = device.control,
        .reconnecting = device.treadmill == TREADMILL_LINK_LISTENING,
        .wifi_state = wifi_state_name(device.wifi),
        .wifi_ssid = wifi_manager_sta_ssid(),
    };
    return http_api_send_obj(req, "200 OK", api_json_status(&status, workout_api_status_json()));
}

static esp_err_t handler_log(httpd_req_t *req)
{
    uint32_t after_id = 0;
    char query[32];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        char val[16];
        if (httpd_query_key_value(query, "after", val, sizeof(val)) == ESP_OK) {
            after_id = (uint32_t)strtoul(val, NULL, 10);
        }
    }

    // The httpd task stack (config.stack_size) cannot hold EVENT_LOG_CAPACITY entries
    event_log_entry_t *entries = malloc(EVENT_LOG_CAPACITY * sizeof(event_log_entry_t));
    if (!entries) {
        return http_api_send(req, "500 Internal Server Error", "{\"error\":\"oom\"}");
    }

    size_t count = event_log_snapshot(after_id, entries, EVENT_LOG_CAPACITY);
    cJSON *log_json = api_json_log(entries, count);
    free(entries);
    return http_api_send_obj(req, "200 OK", log_json);
}

void web_server_set_simulate_callback(web_simulate_cb_t cb)
{
    s_simulate_cb = cb;
}

static ftms_treadmill_data_t simulated_ftms_from_json(const cJSON *json)
{
    const cJSON *speed_item = cJSON_GetObjectItem(json, "speed_kmh");
    const cJSON *incline_item = cJSON_GetObjectItem(json, "incline_pct");

    ftms_treadmill_data_t ftms = {0};
    if (cJSON_IsNumber(speed_item)) {
        ftms.speed_001kmh = telemetry_service_to_treadmill_units((float)speed_item->valuedouble);
        ftms.has_speed = true;
    }
    if (cJSON_IsNumber(incline_item)) {
        ftms.incline_01pct = (int16_t)(incline_item->valuedouble * 10.0);
        ftms.has_incline = true;
    }
    return ftms;
}

static esp_err_t handler_simulate(httpd_req_t *req)
{
    char buf[128];
    cJSON *json = http_api_receive_json(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    if (!s_simulate_cb) {
        cJSON_Delete(json);
        return http_api_send(req, "500 Internal Server Error", "{\"error\":\"no_callback\"}");
    }

    ftms_treadmill_data_t ftms = simulated_ftms_from_json(json);
    cJSON_Delete(json);
    s_simulate_cb(&ftms);

    return http_api_send(req, "200 OK", "{\"status\":\"ok\"}");
}

static const httpd_uri_t uri_status = {
    .uri = "/api/status", .method = HTTP_GET, .handler = handler_status
};
static const httpd_uri_t uri_log = {
    .uri = "/api/log", .method = HTTP_GET, .handler = handler_log
};
static const httpd_uri_t uri_simulate = {
    .uri = "/api/simulate", .method = HTTP_POST, .handler = handler_simulate
};

static esp_err_t register_own_routes(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_status, &uri_log, &uri_simulate,
    };
    return http_api_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}

typedef struct {
    const char *name;
    esp_err_t (*register_routes)(httpd_handle_t server);
} api_module_t;

static const api_module_t s_api_modules[] = {
    {"Own routes", register_own_routes},
    {"Control API", control_api_register},
    {"Treadmill API", treadmill_api_register},
    {"Workout API", workout_api_register},
    {"Config API", config_api_register},
    {"OTA API", ota_api_register},
    {"PWA assets", pwa_assets_register},
};

static esp_err_t register_api_modules(httpd_handle_t server)
{
    for (size_t i = 0; i < sizeof(s_api_modules) / sizeof(s_api_modules[0]); i++) {
        esp_err_t err = s_api_modules[i].register_routes(server);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "%s registration failed: %s", s_api_modules[i].name, esp_err_to_name(err));
            return err;
        }
    }
    return ESP_OK;
}

esp_err_t web_server_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 24;
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.stack_size = 6144;

    httpd_handle_t server = NULL;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server start failed: %s", esp_err_to_name(err));
        return err;
    }

    err = register_api_modules(server);
    if (err != ESP_OK) return err;

    ESP_LOGI(TAG, "Web server started");
    event_log('I', "TreadLink started");
    return ESP_OK;
}
