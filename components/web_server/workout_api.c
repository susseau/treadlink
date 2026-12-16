#include "workout_api.h"
#include "http_json.h"
#include "http_routes.h"
#include "workout_service.h"
#include "workout_trace.h"
#include "esp_log.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define START_BODY_SIZE 128
#define TRACE_CHUNK_ROWS 32
#define TRACE_CSV_LINE_SIZE 96

static const char *TAG = "workout_api";

// Static, not on the 6 KB server stack; the server runs one handler at a time
static workout_trace_row_t s_trace_rows[TRACE_CHUNK_ROWS];
static char s_trace_text[TRACE_CHUNK_ROWS * TRACE_CSV_LINE_SIZE];

// false when the field is missing, not an integer or outside min..max
static bool read_integer(const cJSON *json, const char *name, int min, int max, int *value)
{
    const cJSON *item = cJSON_GetObjectItem(json, name);
    if (!http_json_is_integer(item)) return false;
    if (item->valueint < min || item->valueint > max) return false;
    *value = item->valueint;
    return true;
}

static bool parse_plan(const char *body, workout_plan_t *plan)
{
    cJSON *json = cJSON_Parse(body);
    if (!json) return false;

    int hr_low, hr_high, duration_s;
    bool valid = read_integer(json, "hr_low", 0, UINT8_MAX, &hr_low) &&
                 read_integer(json, "hr_high", 0, UINT8_MAX, &hr_high) &&
                 read_integer(json, "duration_s", 0, INT32_MAX, &duration_s);
    cJSON_Delete(json);
    if (!valid) return false;

    plan->hr_low = (uint8_t)hr_low;
    plan->hr_high = (uint8_t)hr_high;
    plan->duration_s = (uint32_t)duration_s;
    return true;
}

static esp_err_t handler_workout_start(httpd_req_t *req)
{
    char body[START_BODY_SIZE];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_workout\"}");
    }
    body[len] = '\0';

    workout_plan_t plan;
    if (!parse_plan(body, &plan)) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_workout\"}");
    }

    switch (workout_service_start(&plan)) {
    case WORKOUT_START_OK:
        return http_json_send(req, "200 OK", "{\"status\":\"armed\"}");
    case WORKOUT_START_NO_CONTROL:
        return http_json_send(req, "400 Bad Request", "{\"error\":\"no_control\"}");
    case WORKOUT_START_ACTIVE:
        return http_json_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    case WORKOUT_START_INVALID:
        break;
    }
    return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_workout\"}");
}

static esp_err_t handler_workout_stop(httpd_req_t *req)
{
    workout_service_stop();
    return http_json_send(req, "200 OK", "{\"status\":\"idle\"}");
}

// Copies the next rows (the only step under the workout lock) and formats them
// into s_trace_text; *count is 0 past the last row, false when a line does not fit
static bool load_trace_chunk(uint16_t first, uint16_t *count, size_t *text_length)
{
    *count = workout_service_copy_trace(first, s_trace_rows, TRACE_CHUNK_ROWS);

    size_t length = 0;
    for (uint16_t i = 0; i < *count; i++) {
        size_t space = sizeof(s_trace_text) - length;
        int written = workout_trace_format_csv(&s_trace_rows[i], s_trace_text + length, space);
        if (written < 0 || (size_t)written >= space) {
            return false;
        }
        length += (size_t)written;
    }
    *text_length = length;
    return true;
}

static esp_err_t send_trace_rows(httpd_req_t *req)
{
    uint16_t first = 0;
    while (true) {
        uint16_t count;
        size_t text_length;
        if (!load_trace_chunk(first, &count, &text_length)) {
            ESP_LOGE(TAG, "Trace CSV line does not fit the chunk buffer, rows from %u", (unsigned)first);
            return ESP_FAIL;
        }
        if (count == 0) {
            return ESP_OK;
        }
        if (httpd_resp_send_chunk(req, s_trace_text, (ssize_t)text_length) != ESP_OK) {
            return ESP_FAIL;
        }
        first += count;
    }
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

static const httpd_uri_t uri_workout_trace = {
    .uri = "/api/workout/trace", .method = HTTP_GET, .handler = handler_workout_trace
};

esp_err_t workout_api_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {
        &uri_workout_start, &uri_workout_stop, &uri_workout_trace,
    };
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}

int workout_api_status_json(char *buf, size_t size)
{
    workout_status_t status = workout_service_get_status();
    const char *state = workout_state_name(status.state);
    // A second lock after the status: the count only grows or restarts at start
    unsigned trace_rows = workout_service_trace_rows();

    if (status.state == WORKOUT_IDLE) {
        return snprintf(buf, size,
            "{\"state\":\"%s\",\"hr_low\":null,\"hr_high\":null,"
            "\"remaining_s\":null,\"target_kmh\":null,\"trace_rows\":%u}", state, trace_rows);
    }
    if (!status.has_target) {
        return snprintf(buf, size,
            "{\"state\":\"%s\",\"hr_low\":%u,\"hr_high\":%u,"
            "\"remaining_s\":%lu,\"target_kmh\":null,\"trace_rows\":%u}",
            state, (unsigned)status.hr_low, (unsigned)status.hr_high,
            (unsigned long)status.remaining_s, trace_rows);
    }
    return snprintf(buf, size,
        "{\"state\":\"%s\",\"hr_low\":%u,\"hr_high\":%u,"
        "\"remaining_s\":%lu,\"target_kmh\":%.1f,\"trace_rows\":%u}",
        state, (unsigned)status.hr_low, (unsigned)status.hr_high,
        (unsigned long)status.remaining_s, (double)status.target_kmh, trace_rows);
}
