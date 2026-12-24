// Shared HTTP layer of the web server: routes, JSON bodies and responses, restart;
// setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_http_api
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "http_fakes.h"

// The ESP layer is built against the stand-in headers of test/support/idf
#include "../../components/web_server/http_api.c"

#define BODY "{\"a\":1}"
#define INCOMPLETE_BODY "{\"error\":\"incomplete_body\"}"
#define TIMEOUT HTTPD_SOCK_ERR_TIMEOUT
#define COUNT(items) (sizeof(items) / sizeof((items)[0]))

// --- Routes under test ---

static esp_err_t handler_json(httpd_req_t *req)
{
    char buf[16];
    cJSON *json = http_api_receive_json(req, buf, sizeof(buf));
    if (!json) return ESP_OK;
    return http_api_send_obj(req, "200 OK", json);
}

static esp_err_t handler_restart(httpd_req_t *req)
{
    return http_api_send_restart(req, "{\"status\":\"restarting\"}");
}

static esp_err_t handler_ok(httpd_req_t *req)
{
    return http_api_send(req, "200 OK", "{\"status\":\"ok\"}");
}

static const httpd_uri_t uri_json = { .uri = "/json", .method = HTTP_POST, .handler = handler_json };
static const httpd_uri_t uri_restart = { .uri = "/restart", .method = HTTP_POST, .handler = handler_restart };
static const httpd_uri_t uri_a = { .uri = "/a", .method = HTTP_POST, .handler = handler_ok };
static const httpd_uri_t uri_b = { .uri = "/b", .method = HTTP_POST, .handler = handler_ok };

// --- Fixtures ---

void setUp(void)
{
    static const httpd_uri_t *const routes[] = { &uri_json, &uri_restart };

    http_fakes_reset();
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_api_register(NULL, routes, COUNT(routes)));
}

void tearDown(void) {}

static void post_json_in_reads(size_t content_len, const int *reads, size_t read_count)
{
    http_fakes_request_t request = {
        .uri = "/json", .method = HTTP_POST, .body = BODY,
        .content_len = content_len, .reads = reads, .read_count = read_count,
    };
    http_fakes_call(&request);
}

static void post_padded_json(int length)
{
    char body[32];
    snprintf(body, sizeof(body), "%-*s", length, BODY);
    http_fakes_post("/json", body);
}

static void assert_response(const char *status, const char *body)
{
    TEST_ASSERT_EQUAL_STRING(status, http_fakes_status());
    TEST_ASSERT_EQUAL_STRING(body, http_fakes_body());
}

// --- Tests ---

static void test_whole_body_is_parsed(void)
{
    http_fakes_post("/json", BODY);

    assert_response("200 OK", BODY);
}

static void test_body_in_parts_with_timeout_is_joined(void)
{
    static const int reads[] = { 3, TIMEOUT, 4 };

    post_json_in_reads(7, reads, COUNT(reads));

    assert_response("200 OK", BODY);
}

static void test_three_timeouts_in_a_row_are_survived(void)
{
    static const int reads[] = { TIMEOUT, TIMEOUT, TIMEOUT, 7 };

    post_json_in_reads(7, reads, COUNT(reads));

    assert_response("200 OK", BODY);
}

static void test_timeouts_are_counted_per_part(void)
{
    static const int reads[] = { TIMEOUT, TIMEOUT, TIMEOUT, 3, TIMEOUT, TIMEOUT, TIMEOUT, 4 };

    post_json_in_reads(7, reads, COUNT(reads));

    assert_response("200 OK", BODY);
}

static void test_four_timeouts_in_a_row_give_incomplete_body(void)
{
    static const int reads[] = { TIMEOUT, TIMEOUT, TIMEOUT, TIMEOUT, 7 };

    post_json_in_reads(7, reads, COUNT(reads));

    assert_response("400 Bad Request", INCOMPLETE_BODY);
}

// The received part is valid JSON on its own: only the missing bytes make it wrong
static void test_closed_connection_gives_incomplete_body(void)
{
    static const int reads[] = { 7, 0 };

    post_json_in_reads(10, reads, COUNT(reads));

    assert_response("400 Bad Request", INCOMPLETE_BODY);
}

static void test_empty_body_gives_no_body(void)
{
    http_fakes_post("/json", NULL);

    assert_response("400 Bad Request", "{\"error\":\"no_body\"}");
    TEST_ASSERT_EQUAL_size_t(0, http_fakes_read_calls());
}

static void test_broken_json_gives_invalid_json(void)
{
    http_fakes_post("/json", "{\"a\":");

    assert_response("400 Bad Request", "{\"error\":\"invalid_json\"}");
}

static void test_body_size_limit(void)
{
    post_padded_json(15);
    assert_response("200 OK", BODY);

    post_padded_json(16);
    assert_response("413 Content Too Large", "{\"error\":\"body_too_large\"}");
    TEST_ASSERT_EQUAL_size_t(0, http_fakes_read_calls());
}

static void test_failed_route_is_logged_and_returned(void)
{
    static const httpd_uri_t *const routes[] = { &uri_a, &uri_b };
    http_fakes_reset();
    http_fakes_fail_route("/a");

    TEST_ASSERT_EQUAL_INT(ESP_FAIL, http_api_register(NULL, routes, COUNT(routes)));

    TEST_ASSERT_EQUAL_size_t(1, http_fakes_route_count());
    TEST_ASSERT_NOT_NULL(strstr(http_fakes_last_log(), "/a"));
    http_fakes_post("/b", NULL);
    assert_response("200 OK", "{\"status\":\"ok\"}");
}

// The fake restart fails the test when the response is not sent yet
static void test_restart_answers_first(void)
{
    http_fakes_post("/restart", NULL);

    assert_response("200 OK", "{\"status\":\"restarting\"}");
    TEST_ASSERT_EQUAL_INT(1, http_fakes_restarts());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_whole_body_is_parsed);
    RUN_TEST(test_body_in_parts_with_timeout_is_joined);
    RUN_TEST(test_three_timeouts_in_a_row_are_survived);
    RUN_TEST(test_timeouts_are_counted_per_part);
    RUN_TEST(test_four_timeouts_in_a_row_give_incomplete_body);
    RUN_TEST(test_closed_connection_gives_incomplete_body);
    RUN_TEST(test_empty_body_gives_no_body);
    RUN_TEST(test_broken_json_gives_invalid_json);
    RUN_TEST(test_body_size_limit);
    RUN_TEST(test_failed_route_is_logged_and_returned);
    RUN_TEST(test_restart_answers_first);
    return UNITY_END();
}
