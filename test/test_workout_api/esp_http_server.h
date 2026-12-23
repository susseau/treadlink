#pragma once

#include <stddef.h>
#include <sys/types.h>
#include "esp_err.h"

// Native stand-in for ESP-IDF esp_http_server.h: only what workout_api.c and http_body.c use
#define HTTPD_SOCK_ERR_TIMEOUT -3

typedef struct {
    size_t content_len;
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
} httpd_uri_t;

int httpd_req_recv(httpd_req_t *req, char *buf, size_t buf_len);
esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type);
esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value);
esp_err_t httpd_resp_send_chunk(httpd_req_t *req, const char *buf, ssize_t buf_len);
esp_err_t httpd_resp_sendstr_chunk(httpd_req_t *req, const char *str);
