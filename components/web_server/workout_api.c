#include "workout_api.h"
#include "api_json.h"
#include "http_api.h"
#include "workout_plan_json.h"
#include "workout_service.h"
#include "workout_trace.h"
#include "esp_log.h"
#include <stdint.h>

#define START_BODY_MAX_LENGTH 6144
#define TRACE_TEXT_SIZE 1024

static const char *TAG = "workout_api";

// Static, not on the 6 KB server stack; the server runs one handler at a time.
// s_plan_json is the body of a start or the response with the plan
static char s_plan_json[START_BODY_MAX_LENGTH + 1];
static workout_plan_t s_plan;
static char s_trace_text[TRACE_TEXT_SIZE];

static esp_err_t handler_workout_start(httpd_req_t *req)
{
    http_api_body_t body = http_api_receive_body(req, s_plan_json, sizeof(s_plan_json));
    if (body == HTTP_API_BODY_TOO_LARGE) {
        return http_api_send_body_error(req, body);
    }
    if (body != HTTP_API_BODY_OK || !workout_plan_json_parse(s_plan_json, req->content_len, &s_plan)) {
        return http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_workout\"}");
    }

    switch (workout_service_start(&s_plan)) {
    case WORKOUT_START_OK:
        return http_api_send(req, "200 OK", "{\"status\":\"armed\"}");
    case WORKOUT_START_NO_CONTROL:
        return http_api_send(req, "400 Bad Request", "{\"error\":\"no_control\"}");
    case WORKOUT_START_ACTIVE:
        return http_api_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    case WORKOUT_START_INVALID:
        break;
    }
    return http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_workout\"}");
}

static esp_err_t handler_workout_stop(httpd_req_t *req)
{
    workout_service_stop();
    return http_api_send(req, "200 OK", "{\"status\":\"idle\"}");
}

static esp_err_t handler_workout_plan(httpd_req_t *req)
{
    uint64_t workout_id = workout_service_copy_plan(&s_plan);
    if (workout_id == 0) {
        return http_api_send(req, "404 Not Found", "{\"error\":\"no_workout\"}");
    }
    if (workout_plan_json_write(&s_plan, workout_id, s_plan_json, sizeof(s_plan_json)) == 0) {
        ESP_LOGE(TAG, "Plan of %d steps does not fit in the response", (int)s_plan.step_count);
        return http_api_send(req, "500 Internal Server Error", "{\"error\":\"plan_too_long\"}");
    }
    return http_api_send(req, "200 OK", s_plan_json);
}

static esp_err_t send_trace_rows(httpd_req_t *req)
{
    uint16_t first = 0;
    while (first < workout_service_trace_rows()) {
        uint16_t written = workout_service_write_trace_csv(first, s_trace_text, sizeof(s_trace_text));
        if (written == 0) {
            ESP_LOGE(TAG, "No CSV text for trace row %u, download aborted", (unsigned)first);
            return ESP_FAIL;
        }
        if (httpd_resp_sendstr_chunk(req, s_trace_text) != ESP_OK) {
            return ESP_FAIL;
        }
        first += written;
    }
    return ESP_OK;
}

static esp_err_t handler_workout_trace(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/csv");
    httpd_resp_set_hdr(req, "Content-Disposition",
                       "attachment; filename=\"przebieg-treningu.csv\"");

    if (httpd_resp_sendstr_chunk(req, WORKOUT_TRACE_CSV_HEADER) != ESP_OK) {
        return ESP_FAIL;
    }
    if (send_trace_rows(req) != ESP_OK) {
        return ESP_FAIL;
    }
    return httpd_resp_send_chunk(req, NULL, 0) == ESP_OK ? ESP_OK : ESP_FAIL;
}

static const httpd_uri_t uri_workout_start = {
    .uri = "/api/workout/start", .method = HTTP_POST, .handler = handler_workout_start
};
static const httpd_uri_t uri_workout_stop = {
    .uri = "/api/workout/stop", .method = HTTP_POST, .handler = handler_workout_stop
};
static const httpd_uri_t uri_workout_plan = {
    .uri = "/api/workout/plan", .method = HTTP_GET, .handler = handler_workout_plan
};
static const httpd_uri_t uri_workout_trace = {
    .uri = "/api/workout/trace", .method = HTTP_GET, .handler = handler_workout_trace
};

esp_err_t workout_api_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_workout_start, &uri_workout_stop, &uri_workout_plan, &uri_workout_trace,
    };
    return http_api_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}

cJSON *workout_api_status_json(void)
{
    workout_status_t status = workout_service_get_status();
    // Separate locks after the status: the id changes only at start, the count
    // only grows or restarts at start
    uint64_t workout_id = workout_service_workout_id();
    unsigned trace_rows = workout_service_trace_rows();
    return api_json_workout(&status, workout_id, trace_rows);
}
