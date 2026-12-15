#include "http_json.h"

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_status(req, status);
    httpd_resp_sendstr(req, body);
    return ESP_OK;
}

bool http_json_is_integer(const cJSON *item)
{
    // cJSON saturates valueint, so a fraction or an out-of-int value differs from valuedouble
    return cJSON_IsNumber(item) && (double)item->valueint == item->valuedouble;
}
