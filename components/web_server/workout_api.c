#include "workout_api.h"
#include "http_json.h"
#include "workout_service.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define START_BODY_SIZE 128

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

static const httpd_uri_t uri_workout_start = {
    .uri = "/api/workout/start", .method = HTTP_POST, .handler = handler_workout_start
};
static const httpd_uri_t uri_workout_stop = {
    .uri = "/api/workout/stop", .method = HTTP_POST, .handler = handler_workout_stop
};

esp_err_t workout_api_register(httpd_handle_t server)
{
    esp_err_t err = httpd_register_uri_handler(server, &uri_workout_start);
    if (err != ESP_OK) {
        return err;
    }
    return httpd_register_uri_handler(server, &uri_workout_stop);
}

int workout_api_status_json(char *buf, size_t size)
{
    workout_status_t status = workout_service_get_status();
    const char *state = workout_state_name(status.state);

    if (status.state == WORKOUT_IDLE) {
        return snprintf(buf, size,
            "{\"state\":\"%s\",\"hr_low\":null,\"hr_high\":null,"
            "\"remaining_s\":null,\"target_kmh\":null}", state);
    }
    if (!status.has_target) {
        return snprintf(buf, size,
            "{\"state\":\"%s\",\"hr_low\":%u,\"hr_high\":%u,"
            "\"remaining_s\":%lu,\"target_kmh\":null}",
            state, (unsigned)status.hr_low, (unsigned)status.hr_high,
            (unsigned long)status.remaining_s);
    }
    return snprintf(buf, size,
        "{\"state\":\"%s\",\"hr_low\":%u,\"hr_high\":%u,"
        "\"remaining_s\":%lu,\"target_kmh\":%.1f}",
        state, (unsigned)status.hr_low, (unsigned)status.hr_high,
        (unsigned long)status.remaining_s, (double)status.target_kmh);
}
