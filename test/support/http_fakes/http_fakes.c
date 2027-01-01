#include "http_fakes.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "esp_system.h"
#include "event_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MAX_ROUTES 32
#define MAX_FAILING_ROUTES 4
#define MAX_HEADERS 4

typedef struct {
    char field[32];
    char value[64];
} header_t;

static struct {
    const httpd_uri_t *routes[MAX_ROUTES];
    size_t route_count;
    const char *failing_uris[MAX_FAILING_ROUTES];
    size_t failing_uri_count;
    http_fakes_request_t request;
    size_t received;
    size_t read_calls;
    char status[64];
    char content_type[64];
    header_t headers[MAX_HEADERS];
    size_t header_count;
    char body[4096];
    bool response_sent;
    int restarts;
    char last_log[256];
} s_fake;

static const httpd_uri_t *find_route(const char *uri, httpd_method_t method);
static void start_request(const http_fakes_request_t *request);
static bool is_failing(const char *uri);
static int next_read_result(size_t asked);
static void copy_text(char *target, size_t size, const char *text);

// --- Test side ---

void http_fakes_reset(void)
{
    memset(&s_fake, 0, sizeof(s_fake));
}

esp_err_t http_fakes_call(const http_fakes_request_t *request)
{
    const httpd_uri_t *route = find_route(request->uri, request->method);
    TEST_ASSERT_NOT_NULL_MESSAGE(route, request->uri);

    start_request(request);
    httpd_req_t req = {
        .uri = request->uri, .content_len = request->content_len, .user_ctx = route->user_ctx,
    };
    return route->handler(&req);
}

static const httpd_uri_t *find_route(const char *uri, httpd_method_t method)
{
    size_t path_length = strcspn(uri, "?");
    for (size_t i = 0; i < s_fake.route_count; i++) {
        const httpd_uri_t *route = s_fake.routes[i];
        bool is_same_path = strlen(route->uri) == path_length && strncmp(route->uri, uri, path_length) == 0;
        if (is_same_path && route->method == method) return route;
    }
    return NULL;
}

static void start_request(const http_fakes_request_t *request)
{
    s_fake.request = *request;
    s_fake.received = 0;
    s_fake.read_calls = 0;
    copy_text(s_fake.status, sizeof(s_fake.status), "200 OK");
    s_fake.content_type[0] = '\0';
    s_fake.header_count = 0;
    s_fake.body[0] = '\0';
    s_fake.response_sent = false;
}

void http_fakes_post(const char *uri, const char *body)
{
    http_fakes_request_t request = {
        .uri = uri, .method = HTTP_POST, .body = body, .content_len = body ? strlen(body) : 0,
    };
    http_fakes_call(&request);
}

void http_fakes_get(const char *uri)
{
    http_fakes_request_t request = { .uri = uri, .method = HTTP_GET };
    http_fakes_call(&request);
}

void http_fakes_fail_route(const char *uri)
{
    TEST_ASSERT_TRUE_MESSAGE(s_fake.failing_uri_count < MAX_FAILING_ROUTES, "too many failing routes");
    s_fake.failing_uris[s_fake.failing_uri_count++] = uri;
}

size_t http_fakes_route_count(void)
{
    return s_fake.route_count;
}

const char *http_fakes_status(void)
{
    return s_fake.status;
}

const char *http_fakes_body(void)
{
    return s_fake.body;
}

const char *http_fakes_content_type(void)
{
    return s_fake.content_type;
}

const char *http_fakes_header(const char *field)
{
    for (size_t i = 0; i < s_fake.header_count; i++) {
        if (strcmp(s_fake.headers[i].field, field) == 0) return s_fake.headers[i].value;
    }
    return NULL;
}

void http_fakes_assert_response(const char *status, const char *body)
{
    TEST_ASSERT_EQUAL_STRING(status, s_fake.status);
    TEST_ASSERT_EQUAL_STRING(body, s_fake.body);
}

size_t http_fakes_read_calls(void)
{
    return s_fake.read_calls;
}

int http_fakes_restarts(void)
{
    return s_fake.restarts;
}

const char *http_fakes_last_log(void)
{
    return s_fake.last_log;
}

// --- Device side ---

esp_err_t httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t *uri_handler)
{
    (void)handle;
    if (is_failing(uri_handler->uri)) return ESP_FAIL;

    TEST_ASSERT_TRUE_MESSAGE(s_fake.route_count < MAX_ROUTES, "too many routes");
    s_fake.routes[s_fake.route_count++] = uri_handler;
    return ESP_OK;
}

static bool is_failing(const char *uri)
{
    for (size_t i = 0; i < s_fake.failing_uri_count; i++) {
        if (strcmp(s_fake.failing_uris[i], uri) == 0) return true;
    }
    return false;
}

int httpd_req_recv(httpd_req_t *req, char *buf, size_t buf_len)
{
    TEST_ASSERT_TRUE_MESSAGE(buf_len <= req->content_len - s_fake.received, "asked for more than is missing");

    int result = next_read_result(buf_len);
    s_fake.read_calls++;
    if (result <= 0) return result;

    TEST_ASSERT_NOT_NULL_MESSAGE(s_fake.request.body, "read of a request without a body");
    size_t length = (size_t)result < buf_len ? (size_t)result : buf_len;
    memcpy(buf, s_fake.request.body + s_fake.received, length);
    s_fake.received += length;
    return (int)length;
}

static int next_read_result(size_t asked)
{
    if (s_fake.request.read_count == 0) return (int)asked;
    if (s_fake.read_calls >= s_fake.request.read_count) return 0;
    return s_fake.request.reads[s_fake.read_calls];
}

esp_err_t httpd_req_get_url_query_str(httpd_req_t *req, char *buf, size_t buf_len)
{
    const char *mark = strchr(req->uri, '?');
    // ESP-IDF takes a lone "?" for no query too
    if (mark == NULL || mark[1] == '\0') return ESP_ERR_NOT_FOUND;

    const char *query = mark + 1;
    if (strlen(query) >= buf_len) return ESP_ERR_HTTPD_RESULT_TRUNC;
    strcpy(buf, query);
    return ESP_OK;
}

esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status)
{
    (void)req;
    copy_text(s_fake.status, sizeof(s_fake.status), status);
    return ESP_OK;
}

esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type)
{
    (void)req;
    copy_text(s_fake.content_type, sizeof(s_fake.content_type), type);
    return ESP_OK;
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value)
{
    (void)req;
    TEST_ASSERT_TRUE_MESSAGE(s_fake.header_count < MAX_HEADERS, "too many headers");
    header_t *header = &s_fake.headers[s_fake.header_count++];
    copy_text(header->field, sizeof(header->field), field);
    copy_text(header->value, sizeof(header->value), value);
    return ESP_OK;
}

esp_err_t httpd_resp_send(httpd_req_t *req, const char *buf, ssize_t buf_len)
{
    (void)req;
    TEST_ASSERT_TRUE_MESSAGE(buf_len >= 0 && (size_t)buf_len < sizeof(s_fake.body), "response too long for the fake");
    memcpy(s_fake.body, buf, (size_t)buf_len);
    s_fake.body[buf_len] = '\0';
    s_fake.response_sent = true;
    return ESP_OK;
}

esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *str)
{
    (void)req;
    copy_text(s_fake.body, sizeof(s_fake.body), str);
    s_fake.response_sent = true;
    return ESP_OK;
}

static void copy_text(char *target, size_t size, const char *text)
{
    TEST_ASSERT_TRUE_MESSAGE(strlen(text) < size, "response too long for the fake");
    strcpy(target, text);
}

const char *esp_err_to_name(esp_err_t code)
{
    switch (code) {
    case ESP_OK: return "ESP_OK";
    case ESP_FAIL: return "ESP_FAIL";
    case ESP_ERR_INVALID_STATE: return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_TIMEOUT: return "ESP_ERR_TIMEOUT";
    default: return "UNKNOWN ERROR";
    }
}

void esp_restart(void)
{
    TEST_ASSERT_TRUE_MESSAGE(s_fake.response_sent, "restart before the response");
    s_fake.restarts++;
}

void vTaskDelay(TickType_t ticks)
{
    (void)ticks;
}

void event_log(char level, const char *fmt, ...)
{
    (void)level;
    va_list args;
    va_start(args, fmt);
    vsnprintf(s_fake.last_log, sizeof(s_fake.last_log), fmt, args);
    va_end(args);
}
