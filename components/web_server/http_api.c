#include "http_api.h"
#include "event_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Lets the response reach the client before the reboot
#define RESTART_RESPONSE_DELAY_MS 1500

// httpd_req_recv waits recv_wait_timeout (5 s) per try; a longer stall gives the body up
#define MAX_RECV_TIMEOUTS 3

esp_err_t http_api_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count)
{
    esp_err_t first_error = ESP_OK;
    for (size_t i = 0; i < count; i++) {
        esp_err_t err = httpd_register_uri_handler(server, routes[i]);
        if (err == ESP_OK) continue;

        event_log('E', "Nie zarejestrowano endpointu %s: %s", routes[i]->uri, esp_err_to_name(err));
        if (first_error == ESP_OK) {
            first_error = err;
        }
    }
    return first_error;
}

esp_err_t http_api_send_restart(httpd_req_t *req, const char *body)
{
    httpd_resp_set_hdr(req, "Connection", "close");
    http_api_send(req, "200 OK", body);
    vTaskDelay(pdMS_TO_TICKS(RESTART_RESPONSE_DELAY_MS));
    esp_restart();
    return ESP_OK;
}

esp_err_t http_api_send_obj(httpd_req_t *req, const char *status, cJSON *obj)
{
    char *body = obj ? cJSON_PrintUnformatted(obj) : NULL;
    cJSON_Delete(obj);
    if (!body) {
        return http_api_send(req, "500 Internal Server Error", "{\"error\":\"oom\"}");
    }
    http_api_send(req, status, body);
    cJSON_free(body);
    return ESP_OK;
}

cJSON *http_api_receive_json(httpd_req_t *req, char *buf, size_t buf_size)
{
    http_api_body_t result = http_api_receive_body(req, buf, buf_size);
    if (result != HTTP_API_BODY_OK) {
        http_api_send_body_error(req, result);
        return NULL;
    }

    cJSON *json = cJSON_Parse(buf);
    if (!json) {
        http_api_send(req, "400 Bad Request", "{\"error\":\"invalid_json\"}");
    }
    return json;
}

esp_err_t http_api_send_body_error(httpd_req_t *req, http_api_body_t result)
{
    switch (result) {
    case HTTP_API_BODY_EMPTY:
        return http_api_send(req, "400 Bad Request", "{\"error\":\"no_body\"}");
    case HTTP_API_BODY_TOO_LARGE:
        return http_api_send(req, "413 Content Too Large", "{\"error\":\"body_too_large\"}");
    case HTTP_API_BODY_INCOMPLETE:
        return http_api_send(req, "400 Bad Request", "{\"error\":\"incomplete_body\"}");
    case HTTP_API_BODY_OK:
        break;
    }
    return ESP_FAIL;
}

esp_err_t http_api_send(httpd_req_t *req, const char *status, const char *body)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_status(req, status);
    httpd_resp_sendstr(req, body);
    return ESP_OK;
}

http_api_body_t http_api_receive_body(httpd_req_t *req, char *buf, size_t buf_size)
{
    if (req->content_len == 0) return HTTP_API_BODY_EMPTY;
    if (req->content_len >= buf_size) return HTTP_API_BODY_TOO_LARGE;

    size_t received = 0;
    while (received < req->content_len) {
        int length = http_api_receive_part(req, buf + received, req->content_len - received);
        if (length <= 0) return HTTP_API_BODY_INCOMPLETE;

        received += (size_t)length;
    }
    buf[received] = '\0';
    return HTTP_API_BODY_OK;
}

int http_api_receive_part(httpd_req_t *req, char *buf, size_t size)
{
    int length = httpd_req_recv(req, buf, size);
    for (int retries = 0; length == HTTPD_SOCK_ERR_TIMEOUT && retries < MAX_RECV_TIMEOUTS; retries++) {
        length = httpd_req_recv(req, buf, size);
    }
    return length;
}
