#pragma once

#include "esp_err.h"

// Native stand-in for ESP-IDF esp_http_server.h: a route is only looked up and called by the test
typedef struct {
    int unused;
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
