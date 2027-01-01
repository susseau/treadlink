#pragma once

#include <stddef.h>
#include "esp_http_server.h"

// HTTP server, restart and event log fakes shared by the tests of components/web_server.
// Chunked responses and request headers are left to the tests that use them.

// Length of an array, for read_count
#define COUNT(items) (sizeof(items) / sizeof((items)[0]))

typedef struct {
    const char *uri;        // with the query, if any
    httpd_method_t method;
    const char *body;       // NULL = no body
    size_t content_len;
    const int *reads;       // next httpd_req_recv results: part size or error
    size_t read_count;      // 0 = every read gives all it asks for
} http_fakes_request_t;

// Forgets routes, failing routes, response, read and restart counts and the last log entry
void http_fakes_reset(void);
// Sends a request to the route registered for its uri up to "?" and returns the handler result; an
// unknown route fails the test.
// Past the last of reads the client has closed the connection.
esp_err_t http_fakes_call(const http_fakes_request_t *request);
// POST of the whole body, given in reads as long as the handler asks for
void http_fakes_post(const char *uri, const char *body);
// GET without a body
void http_fakes_get(const char *uri);
// Makes the next registrations of uri fail with ESP_FAIL
void http_fakes_fail_route(const char *uri);
size_t http_fakes_route_count(void);
// Response to the last request; the status is "200 OK" unless the handler sets another
const char *http_fakes_status(void);
const char *http_fakes_body(void);
// Content type set by the handler of the last request; empty when it set none
const char *http_fakes_content_type(void);
// Value of a header set by the handler of the last request; NULL when it did not set it
const char *http_fakes_header(const char *field);
void http_fakes_assert_response(const char *status, const char *body);
size_t http_fakes_read_calls(void);
int http_fakes_restarts(void);
const char *http_fakes_last_log(void);
