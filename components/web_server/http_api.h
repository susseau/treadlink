#pragma once

#include "cJSON.h"
#include "esp_err.h"
#include "esp_http_server.h"
#include <stddef.h>

// HTTP layer shared by the handlers of the web_server component: routes, request bodies, responses

typedef enum {
    HTTP_API_BODY_OK,
    HTTP_API_BODY_EMPTY,
    HTTP_API_BODY_TOO_LARGE,
    HTTP_API_BODY_INCOMPLETE,
} http_api_body_t;

// Registers every route; logs each failure as an 'E' entry; returns the first error or ESP_OK
esp_err_t http_api_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count);

esp_err_t http_api_send(httpd_req_t *req, const char *status, const char *body);
// Prints and sends obj, taking ownership (always freed); NULL obj or a failed print answers 500 oom
esp_err_t http_api_send_obj(httpd_req_t *req, const char *status, cJSON *obj);
// Answers 200 with body and Connection: close, then restarts the device
esp_err_t http_api_send_restart(httpd_req_t *req, const char *body);

// Reads the next part of the body, at most size bytes, surviving short stalls. Returns its length,
// or the httpd_req_recv error (0 or negative) when the body is cut off; sends no HTTP response.
int http_api_receive_part(httpd_req_t *req, char *buf, size_t size);
// Reads the whole body into buf and ends it with a NUL, so it has to be shorter than buf_size;
// an empty or too large body is not read at all. Sends no HTTP response.
http_api_body_t http_api_receive_body(httpd_req_t *req, char *buf, size_t buf_size);
// Answers a failed http_api_receive_body; HTTP_API_BODY_OK is no error: sends nothing, returns ESP_FAIL
esp_err_t http_api_send_body_error(httpd_req_t *req, http_api_body_t result);
// Reads a JSON request body into buf; on failure answers the error itself and returns NULL
cJSON *http_api_receive_json(httpd_req_t *req, char *buf, size_t buf_size);
