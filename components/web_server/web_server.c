#include "web_server.h"
#include "api_json.h"
#include "http_json.h"
#include "http_routes.h"
#include "event_log.h"
#include "workout_api.h"
#include "treadmill_api.h"
#include "control_api.h"
#include "config_api.h"
#include "ota_api.h"
#include "pwa_assets.h"
#include "settings.h"
#include "telemetry_service.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "wifi_manager.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_app_desc.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "web_server";

extern const uint8_t index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_gz_end[] asm("_binary_index_html_gz_end");

// Simulate callback
static web_simulate_cb_t s_simulate_cb;

typedef struct {
    telemetry_sample_t sample;
    bool treadmill_connected;
    bool garmin_connected;
} live_state_t;

// Shared state protected by mutex
static SemaphoreHandle_t s_mutex;
static live_state_t s_live;

// --- Handlers ---

static esp_err_t handler_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_send(req, (const char *)index_html_gz_start, index_html_gz_end - index_html_gz_start);
    return ESP_OK;
}

// Measurements read as zero while the treadmill is not connected (avoids stale sim data)
static live_state_t snapshot_visible_live_data(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    live_state_t live = s_live;
    xSemaphoreGive(s_mutex);

    if (!live.treadmill_connected) {
        live.sample = (telemetry_sample_t){0};
    }
    return live;
}

static esp_err_t handler_status(httpd_req_t *req)
{
    live_state_t live = snapshot_visible_live_data();
    treadlink_config_t config = settings_get();
    const api_status_t status = {
        .version = esp_app_get_description()->version,
        .treadmill_connected = live.treadmill_connected,
        .garmin_connected = live.garmin_connected,
        .speed_kmh = live.sample.speed_kmh,
        .cadence_spm = live.sample.rsc.cadence_spm,
        .distance_m = live.sample.distance_m,
        .incline_pct = live.sample.incline_pct,
        .hr_bpm = live.sample.hr_bpm,
        .elapsed_s = live.sample.elapsed_s,
        .speed_is_mph = telemetry_service_is_mph(),
        .treadmill_name = config.treadmill_name,
        .treadmill_addr = config.treadmill_addr,
        .control = ftms_cmd_control_status(),
        .reconnecting = ftms_client_get_state() == FTMS_STATE_RECONNECTING,
        .wifi_state = wifi_state_name(wifi_manager_state()),
        .wifi_ssid = wifi_manager_sta_ssid(),
    };
    return http_json_send_obj(req, "200 OK", api_json_status(&status, workout_api_status_json()));
}

static esp_err_t handler_log(httpd_req_t *req)
{
    uint32_t after_id = 0;
    char query[32];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        char val[16];
        if (httpd_query_key_value(query, "after", val, sizeof(val)) == ESP_OK) {
            after_id = (uint32_t)atoi(val);
        }
    }

    // The httpd task stack (config.stack_size) cannot hold EVENT_LOG_CAPACITY entries
    event_log_entry_t *entries = malloc(EVENT_LOG_CAPACITY * sizeof(event_log_entry_t));
    if (!entries) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"oom\"}");
    }

    size_t count = event_log_snapshot(after_id, entries, EVENT_LOG_CAPACITY);
    cJSON *log_json = api_json_log(entries, count);
    free(entries);
    return http_json_send_obj(req, "200 OK", log_json);
}

// --- Simulate ---

void web_server_set_simulate_callback(web_simulate_cb_t cb)
{
    s_simulate_cb = cb;
}

static esp_err_t handler_simulate(httpd_req_t *req)
{
    char buf[128];
    cJSON *json = http_json_receive(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    if (!s_simulate_cb) {
        cJSON_Delete(json);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"error\":\"no_callback\"}");
        return ESP_OK;
    }

    const cJSON *speed_item = cJSON_GetObjectItem(json, "speed_kmh");
    const cJSON *incline_item = cJSON_GetObjectItem(json, "incline_pct");

    ftms_treadmill_data_t ftms = {0};
    if (cJSON_IsNumber(speed_item)) {
        ftms.speed_001kmh = telemetry_service_to_treadmill_units((float)speed_item->valuedouble);
    }
    if (cJSON_IsNumber(incline_item)) {
        ftms.incline_01pct = (int16_t)(incline_item->valuedouble * 10.0);
        ftms.has_incline = true;
    }

    cJSON_Delete(json);
    s_simulate_cb(&ftms);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"status\":\"ok\"}");
    return ESP_OK;
}

// --- URI registration ---

static const httpd_uri_t uri_index = {
    .uri = "/", .method = HTTP_GET, .handler = handler_index
};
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
        &uri_index, &uri_status, &uri_log, &uri_simulate,
    };
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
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

esp_err_t web_server_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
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

void web_server_update_data(const telemetry_sample_t *sample, bool treadmill_connected,
                            bool garmin_connected)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_live.sample = *sample;
    s_live.treadmill_connected = treadmill_connected;
    s_live.garmin_connected = garmin_connected;
    xSemaphoreGive(s_mutex);
}

void web_server_set_connection_status(bool treadmill_connected, bool garmin_connected)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    // A reconnect sets the flag before the first new sample, so the old one must not survive
    if (!treadmill_connected && s_live.treadmill_connected) {
        s_live.sample = (telemetry_sample_t){0};
    }
    s_live.treadmill_connected = treadmill_connected;
    s_live.garmin_connected = garmin_connected;
    xSemaphoreGive(s_mutex);
}
