#pragma once

#include <stddef.h>
#include <sys/types.h>
#include "esp_err.h"

// Native stand-in for ESP-IDF esp_http_server.h: only what components/web_server uses in tests
#define HTTPD_SOCK_ERR_TIMEOUT -3
#define ESP_ERR_HTTPD_RESULT_TRUNC 0xb004

typedef struct {
    const char *uri;
    size_t content_len;
    void *user_ctx;
} httpd_req_t;

typedef void *httpd_handle_t;

typedef enum {
    HTTP_GET,
    HTTP_POST,
} httpd_method_t;

typedef struct {
    const char *uri;
    httpd_method_t method;
    esp_err_t (*handler)(httpd_req_t *req);
    void *user_ctx;
} httpd_uri_t;

esp_err_t httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t *uri_handler);
int httpd_req_recv(httpd_req_t *req, char *buf, size_t buf_len);
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *req, const char *field, char *val, size_t val_size);
esp_err_t httpd_req_get_url_query_str(httpd_req_t *req, char *buf, size_t buf_len);
esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status);
esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type);
esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value);
esp_err_t httpd_resp_send(httpd_req_t *req, const char *buf, ssize_t buf_len);
esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *str);
esp_err_t httpd_resp_send_chunk(httpd_req_t *req, const char *buf, ssize_t buf_len);
esp_err_t httpd_resp_sendstr_chunk(httpd_req_t *req, const char *str);
