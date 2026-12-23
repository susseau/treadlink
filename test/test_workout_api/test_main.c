// HTTP API of the workout: start and trace download; setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_workout_api
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "workout_harness.h"

// The ESP layer is built against the stand-in headers of this directory
#include "../../components/web_server/http_body.c"
#include "../../components/web_server/workout_api.c"

#define STEP(hr_low, hr_high, duration_s) \
    "{\"hr_low\":" #hr_low ",\"hr_high\":" #hr_high ",\"duration_s\":" #duration_s "}"
#define PLAN(steps) "{\"steps\":[" steps "]}"

// The example of README.md
#define EXAMPLE_BODY \
    "{\"jump\":\"boost\",\"steps\":[" STEP(115, 138, 420) "," \
    "{\"repeat\":3,\"steps\":[" STEP(138, 148, 480) "," STEP(115, 138, 180) "]}]}"

#define INVALID_WORKOUT "{\"error\":\"invalid_workout\"}"
#define WORKOUT_ACTIVE "{\"error\":\"workout_active\"}"
#define TRACE_HEADER \
    "t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh,step,phase\n"

// --- HTTP fakes ---

// Results of the next httpd_req_recv calls: a part size in bytes or an error.
// Past the last one the client has closed the connection.
static const int *s_reads;
static size_t s_read_count;
static size_t s_read_calls;
static const char *s_request_text;
static size_t s_received;

static char s_response_status[64];
static char s_response_body[256];
static const httpd_uri_t *const *s_routes;
static size_t s_route_count;

// The downloaded text, joined from its chunks; an empty chunk ends the download
static char s_download[8192];
static size_t s_download_length;
static bool s_download_ended;
static size_t s_sendstr_calls;
static size_t s_failing_sendstr_call;  // 1-based, 0 = none fails

int httpd_req_recv(httpd_req_t *req, char *buf, size_t buf_len)
{
    TEST_ASSERT_TRUE_MESSAGE(buf_len <= req->content_len - s_received, "asked for more than is missing");

    int result = s_read_calls < s_read_count ? s_reads[s_read_calls] : 0;
    s_read_calls++;
    if (result <= 0) return result;

    size_t length = (size_t)result < buf_len ? (size_t)result : buf_len;
    memcpy(buf, s_request_text + s_received, length);
    s_received += length;
    return (int)length;
}

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body)
{
    (void)req;
    snprintf(s_response_status, sizeof(s_response_status), "%s", status);
    snprintf(s_response_body, sizeof(s_response_body), "%s", body);
    return ESP_OK;
}

esp_err_t http_routes_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count)
{
    (void)server;
    s_routes = routes;
    s_route_count = count;
    return ESP_OK;
}

esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type)
{
    (void)req;
    (void)type;
    return ESP_OK;
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value)
{
    (void)req;
    (void)field;
    (void)value;
    return ESP_OK;
}

static void receive_chunk(const char *text, size_t length)
{
    TEST_ASSERT_FALSE_MESSAGE(s_download_ended, "chunk after the end of the download");
    if (length == 0) {
        s_download_ended = true;
        return;
    }
    TEST_ASSERT_TRUE_MESSAGE(length < sizeof(s_download) - s_download_length, "download too long");
    memcpy(s_download + s_download_length, text, length);
    s_download_length += length;
    s_download[s_download_length] = '\0';
}

esp_err_t httpd_resp_send_chunk(httpd_req_t *req, const char *buf, ssize_t buf_len)
{
    (void)req;
    TEST_ASSERT_TRUE_MESSAGE(buf_len >= 0, "negative chunk length");
    receive_chunk(buf, (size_t)buf_len);
    return ESP_OK;
}

esp_err_t httpd_resp_sendstr_chunk(httpd_req_t *req, const char *str)
{
    (void)req;
    s_sendstr_calls++;
    if (s_sendstr_calls == s_failing_sendstr_call) return ESP_FAIL;

    receive_chunk(str, strlen(str));
    return ESP_OK;
}

// --- Workout service fake: the real workout without the mutex and the treadmill ---

static bool s_has_control;
static workout_trace_t s_trace;
static bool s_trace_read_gives_nothing;

workout_start_result_t workout_service_start(const workout_plan_t *plan)
{
    return workout_start(&harness.workout, plan, &HARNESS_LIMITS, s_has_control, harness.now_ms);
}

void workout_service_stop(void)
{
    workout_stop(&harness.workout);
}

workout_status_t workout_service_get_status(void)
{
    return harness_status();
}

uint16_t workout_service_trace_rows(void)
{
    return workout_trace_count(&s_trace);
}

uint16_t workout_service_write_trace_csv(uint16_t first, char *buf, size_t size)
{
    if (s_trace_read_gives_nothing) return 0;

    return workout_trace_write_csv(&s_trace, first, buf, size);
}

// --- Fixtures ---

void setUp(void)
{
    harness_reset();
    s_has_control = true;
    workout_trace_clear(&s_trace);
    s_trace_read_gives_nothing = false;
    s_download[0] = '\0';
    s_download_length = 0;
    s_download_ended = false;
    s_sendstr_calls = 0;
    s_failing_sendstr_call = 0;
    workout_api_register(NULL);
}

void tearDown(void) {}

static esp_err_t call_route(const char *uri, httpd_method_t method, httpd_req_t *req)
{
    for (size_t i = 0; i < s_route_count; i++) {
        if (strcmp(s_routes[i]->uri, uri) == 0 && s_routes[i]->method == method) {
            return s_routes[i]->handler(req);
        }
    }
    TEST_FAIL_MESSAGE(uri);
    return ESP_FAIL;
}

static void post_start_in_reads(const char *text, size_t content_len, const int *reads, size_t read_count)
{
    s_request_text = text;
    s_received = 0;
    s_reads = reads;
    s_read_count = read_count;
    s_read_calls = 0;
    s_response_status[0] = '\0';
    s_response_body[0] = '\0';

    httpd_req_t req = { .content_len = content_len };
    call_route("/api/workout/start", HTTP_POST, &req);
}

static void post_start(const char *text)
{
    const int whole_body[] = { (int)strlen(text) };
    post_start_in_reads(text, strlen(text), whole_body, 1);
}

static void post_padded_example(size_t length)
{
    static char body[4097 + 1];
    memset(body, ' ', length);
    memcpy(body, EXAMPLE_BODY, strlen(EXAMPLE_BODY));
    body[length] = '\0';
    post_start(body);
}

static void assert_response(const char *status, const char *body, const char *request)
{
    TEST_ASSERT_EQUAL_STRING_MESSAGE(status, s_response_status, request);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(body, s_response_body, request);
}

static void assert_armed(void)
{
    assert_response("200 OK", "{\"status\":\"armed\"}", s_request_text);
    TEST_ASSERT_EQUAL_INT(WORKOUT_ARMED, harness_status().state);
}

static void assert_rejected_in_idle(void)
{
    assert_response("400 Bad Request", INVALID_WORKOUT, s_request_text);
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
}

static esp_err_t get_trace(void)
{
    httpd_req_t req = { .content_len = 0 };
    return call_route("/api/workout/trace", HTTP_GET, &req);
}

static void record_trace_rows(uint16_t row_count)
{
    for (uint16_t i = 1; i <= row_count; i++) {
        workout_trace_sample_t sample = {
            .t_s = i * 5, .state = "running", .hr_bpm = 124, .hr_low = 115, .hr_high = 138, .step = 1,
        };
        TEST_ASSERT_TRUE(workout_trace_record(&s_trace, &sample));
    }
}

// --- Tests ---

static void test_valid_body_arms_workout(void)
{
    post_start(EXAMPLE_BODY);

    assert_armed();
}

static void test_body_in_parts_is_joined(void)
{
    static const int reads[] = { 50, HTTPD_SOCK_ERR_TIMEOUT, 50, 50, 50, 50, 50 };

    post_start_in_reads(EXAMPLE_BODY, strlen(EXAMPLE_BODY), reads, sizeof(reads) / sizeof(reads[0]));

    assert_armed();
}

static void test_body_of_4096_bytes_is_accepted(void)
{
    post_padded_example(4096);
    assert_armed();

    harness_reset();
    post_padded_example(4097);
    assert_rejected_in_idle();
    TEST_ASSERT_EQUAL_size_t(0, s_read_calls);
}

// The received part is a valid workout on its own: only the missing bytes make it wrong
static void test_cut_body_starts_nothing(void)
{
    const int reads[] = { (int)strlen(EXAMPLE_BODY), 0 };

    post_start_in_reads(EXAMPLE_BODY, strlen(EXAMPLE_BODY) + 10, reads, 2);

    assert_rejected_in_idle();
}

static void test_repeated_timeouts_reject_body(void)
{
    const int reads[] = {
        HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT,
        (int)strlen(EXAMPLE_BODY),
    };

    post_start_in_reads(EXAMPLE_BODY, strlen(EXAMPLE_BODY), reads, 5);

    assert_rejected_in_idle();
}

static void test_invalid_ranges_are_refused_when_idle(void)
{
    static const char *const bodies[] = {
        PLAN(STEP(117, 137, 29) "," STEP(117, 137, 60)),
        PLAN(STEP(117, 137, 59)),
        PLAN(STEP(117, 137, 3600) "," STEP(117, 137, 3601)),
        PLAN(STEP(-1, 137, 60)),
        PLAN(STEP(137, 137, 60)),
        PLAN(STEP(117, 176, 60)),
        PLAN(STEP(117, 393, 60)),
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        post_start(bodies[i]);
        assert_rejected_in_idle();
    }
}

static void test_error_order(void)
{
    harness_start_running(&HARNESS_TEN_MINUTE_PLAN, 6.0f);

    post_start("{\"steps\":[");
    assert_response("400 Bad Request", INVALID_WORKOUT, "syntax error while running");
    post_start(PLAN(STEP(117, 393, 60)));
    assert_response("409 Conflict", WORKOUT_ACTIVE, "invalid range while running");
    post_start(EXAMPLE_BODY);
    assert_response("409 Conflict", WORKOUT_ACTIVE, "valid plan while running");

    harness_reset();
    s_has_control = false;
    post_start(PLAN(STEP(117, 393, 60)));
    assert_response("400 Bad Request", INVALID_WORKOUT, "invalid range without control");
    post_start(EXAMPLE_BODY);
    assert_response("400 Bad Request", "{\"error\":\"no_control\"}", "valid plan without control");
}

static void test_trace_download_holds_every_row(void)
{
    static char expected[sizeof(s_download)];
    size_t length = (size_t)snprintf(expected, sizeof(expected), "%s", TRACE_HEADER);
    for (unsigned t_s = 5; t_s <= 500; t_s += 5) {
        length += (size_t)snprintf(expected + length, sizeof(expected) - length,
                                   "%u,running,124,,0.00,,115,138,,,1,\n", t_s);
    }
    record_trace_rows(100);

    esp_err_t result = get_trace();

    TEST_ASSERT_EQUAL_INT(ESP_OK, result);
    TEST_ASSERT_EQUAL_STRING(expected, s_download);
    TEST_ASSERT_TRUE(s_download_ended);
}

static void test_empty_trace_download_holds_header_only(void)
{
    esp_err_t result = get_trace();

    TEST_ASSERT_EQUAL_INT(ESP_OK, result);
    TEST_ASSERT_EQUAL_STRING(TRACE_HEADER, s_download);
    TEST_ASSERT_TRUE(s_download_ended);
}

static void test_trace_read_without_rows_aborts_download(void)
{
    record_trace_rows(3);
    s_trace_read_gives_nothing = true;

    esp_err_t result = get_trace();

    TEST_ASSERT_EQUAL_INT(ESP_FAIL, result);
    TEST_ASSERT_FALSE(s_download_ended);
}

static void test_failed_chunk_send_aborts_download(void)
{
    record_trace_rows(100);
    s_failing_sendstr_call = 2;  // the first portion of rows, after the header

    esp_err_t result = get_trace();

    TEST_ASSERT_EQUAL_INT(ESP_FAIL, result);
    TEST_ASSERT_EQUAL_size_t(2, s_sendstr_calls);
    TEST_ASSERT_FALSE(s_download_ended);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_valid_body_arms_workout);
    RUN_TEST(test_body_in_parts_is_joined);
    RUN_TEST(test_body_of_4096_bytes_is_accepted);
    RUN_TEST(test_cut_body_starts_nothing);
    RUN_TEST(test_repeated_timeouts_reject_body);
    RUN_TEST(test_invalid_ranges_are_refused_when_idle);
    RUN_TEST(test_error_order);
    RUN_TEST(test_trace_download_holds_every_row);
    RUN_TEST(test_empty_trace_download_holds_header_only);
    RUN_TEST(test_trace_read_without_rows_aborts_download);
    RUN_TEST(test_failed_chunk_send_aborts_download);
    return UNITY_END();
}
