#include "http_json.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Lets the response reach the client before the reboot
#define RESTART_RESPONSE_DELAY_MS 1500

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_status(req, status);
    httpd_resp_sendstr(req, body);
    return ESP_OK;
}

esp_err_t http_json_send_obj(httpd_req_t *req, const char *status, cJSON *obj)
{
    char *body = obj ? cJSON_PrintUnformatted(obj) : NULL;
    cJSON_Delete(obj);
    if (!body) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"oom\"}");
    }
    http_json_send(req, status, body);
    cJSON_free(body);
    return ESP_OK;
}

bool http_json_is_integer(const cJSON *item)
{
    // cJSON saturates valueint, so a fraction or an out-of-int value differs from valuedouble
    return cJSON_IsNumber(item) && (double)item->valueint == item->valuedouble;
}

cJSON *http_json_receive(httpd_req_t *req, char *buf, size_t buf_size)
{
    int len = httpd_req_recv(req, buf, buf_size - 1);
    if (len <= 0) {
        http_json_send(req, "400 Bad Request", "{\"error\":\"no_body\"}");
        return NULL;
    }
    buf[len] = '\0';

    cJSON *json = cJSON_Parse(buf);
    if (!json) {
        http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_json\"}");
    }
    return json;
}

esp_err_t http_json_send_restart(httpd_req_t *req, const char *body)
{
    httpd_resp_set_hdr(req, "Connection", "close");
    http_json_send(req, "200 OK", body);
    vTaskDelay(pdMS_TO_TICKS(RESTART_RESPONSE_DELAY_MS));
    esp_restart();
    return ESP_OK;
}
