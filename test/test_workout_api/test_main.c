// HTTP API of the workout: start, status, plan and trace download; setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_workout_api
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "http_fakes.h"
#include "workout_harness.h"

// The ESP layer is built against the stand-in headers of test/support/idf and this directory
#include "../../components/web_server/http_api.c"
#include "../../components/web_server/workout_api.c"

#define STEP(hr_low, hr_high, duration_s) \
    "{\"hr_low\":" #hr_low ",\"hr_high\":" #hr_high ",\"duration_s\":" #duration_s "}"
#define KIND_STEP(hr_low, hr_high, duration_s, kind) \
    "{\"hr_low\":" #hr_low ",\"hr_high\":" #hr_high ",\"duration_s\":" #duration_s ",\"kind\":\"" kind "\"}"
#define PLAN(steps) "{\"steps\":[" steps "]}"

// The example of README.md
#define EXAMPLE_BODY \
    "{\"jump\":\"boost\",\"steps\":[" STEP(115, 138, 420) "," \
    "{\"repeat\":3,\"steps\":[" STEP(138, 148, 480) "," STEP(115, 138, 180) "]}]}"

#define INVALID_WORKOUT "{\"error\":\"invalid_workout\"}"
#define WORKOUT_ACTIVE "{\"error\":\"workout_active\"}"
#define TRACE_HEADER \
    "t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh,step,phase\n"
#define TRACE_URI "/api/workout/trace"

// --- Chunked download fake ---

// The downloaded text, joined from its chunks; an empty chunk ends the download
static char s_download[8192];
static size_t s_download_length;
static bool s_download_ended;
static size_t s_sendstr_calls;
static size_t s_failing_sendstr_call;  // 1-based, 0 = none fails

static void clear_download(void)
{
    s_download[0] = '\0';
    s_download_length = 0;
    s_download_ended = false;
    s_sendstr_calls = 0;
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
static uint64_t s_workout_id;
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

uint64_t workout_service_workout_id(void)
{
    return s_workout_id;
}

uint64_t workout_service_copy_plan(workout_started_plan_t *started)
{
    if (s_workout_id != 0) workout_copy_started_plan(&harness.workout, started);
    return s_workout_id;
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

// Names the request in the messages of failed assertions
static const char *s_request_text;

void setUp(void)
{
    http_fakes_reset();
    harness_reset();
    s_has_control = true;
    s_workout_id = 0;
    workout_trace_clear(&s_trace);
    s_trace_read_gives_nothing = false;
    clear_download();
    s_failing_sendstr_call = 0;
    workout_api_register(NULL);
}

void tearDown(void) {}

static void post_start_in_reads(const char *text, size_t content_len, const int *reads, size_t read_count)
{
    s_request_text = text;
    http_fakes_request_t request = {
        .uri = "/api/workout/start", .method = HTTP_POST, .body = text,
        .content_len = content_len, .reads = reads, .read_count = read_count,
    };
    http_fakes_call(&request);
}

static void post_start(const char *text)
{
    post_start_in_reads(text, strlen(text), NULL, 0);
}

static void post_padded_example(size_t length)
{
    static char body[6145 + 1];
    memset(body, ' ', length);
    memcpy(body, EXAMPLE_BODY, strlen(EXAMPLE_BODY));
    body[length] = '\0';
    post_start(body);
}

static void assert_response(const char *status, const char *body, const char *request)
{
    TEST_ASSERT_EQUAL_STRING_MESSAGE(status, http_fakes_status(), request);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(body, http_fakes_body(), request);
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

static esp_err_t get_trace_at(const char *uri)
{
    clear_download();
    http_fakes_request_t request = { .uri = uri, .method = HTTP_GET };
    return http_fakes_call(&request);
}

static esp_err_t get_trace(void)
{
    return get_trace_at(TRACE_URI);
}

static void assert_trace_downloaded(const char *uri, const char *expected)
{
    esp_err_t result = get_trace_at(uri);

    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, uri);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("200 OK", http_fakes_status(), uri);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expected, s_download, uri);
    TEST_ASSERT_TRUE_MESSAGE(s_download_ended, uri);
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

    post_start_in_reads(EXAMPLE_BODY, strlen(EXAMPLE_BODY), reads, COUNT(reads));

    assert_armed();
}

static void test_body_of_6144_bytes_is_accepted(void)
{
    post_padded_example(6144);
    assert_armed();

    harness_reset();
    post_padded_example(6145);
    assert_response("413 Content Too Large", "{\"error\":\"body_too_large\"}", "6145 bytes");
    TEST_ASSERT_EQUAL_INT(WORKOUT_IDLE, harness_status().state);
    TEST_ASSERT_EQUAL_size_t(0, http_fakes_read_calls());
}

static void test_empty_body_is_invalid_workout(void)
{
    post_start("");

    assert_rejected_in_idle();
}

// The received part is a valid workout on its own: only the missing bytes make it wrong
static void test_cut_body_starts_nothing(void)
{
    const int reads[] = { (int)strlen(EXAMPLE_BODY), 0 };

    post_start_in_reads(EXAMPLE_BODY, strlen(EXAMPLE_BODY) + 10, reads, COUNT(reads));

    assert_rejected_in_idle();
}

static void test_repeated_timeouts_reject_body(void)
{
    const int reads[] = {
        HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT,
        (int)strlen(EXAMPLE_BODY),
    };

    post_start_in_reads(EXAMPLE_BODY, strlen(EXAMPLE_BODY), reads, COUNT(reads));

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

static void test_status_holds_workout_id(void)
{
    s_workout_id = UINT64_C(0xfedcba9876543210);

    cJSON *status = workout_api_status_json();

    TEST_ASSERT_NOT_NULL(status);
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(status, "id");
    TEST_ASSERT_TRUE(cJSON_IsString(id));
    TEST_ASSERT_EQUAL_STRING("fedcba9876543210", id->valuestring);
    cJSON_Delete(status);
}

static void test_plan_without_workout_is_not_found(void)
{
    http_fakes_get("/api/workout/plan");

    http_fakes_assert_response("404 Not Found", "{\"error\":\"no_workout\"}");
}

static void test_plan_of_started_workout_is_sent(void)
{
    post_start(PLAN(STEP(115, 138, 420) "," STEP(138, 148, 480)));
    assert_armed();
    s_workout_id = 0xaa;

    http_fakes_get("/api/workout/plan");

    http_fakes_assert_response(
        "200 OK",
        "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":1.6,\"speed_max_kmh\":11.0,\"steps\":["
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":420,\"kind\":null,\"usual_speed_kmh\":null},"
        "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480,\"kind\":null,\"usual_speed_kmh\":null}]}");
}

static void test_plan_of_started_workout_keeps_step_kinds(void)
{
    post_start(PLAN(KIND_STEP(115, 138, 420, "warmup") ","
                    "{\"repeat\":2,\"steps\":[" KIND_STEP(138, 148, 480, "interval") ","
                    KIND_STEP(107, 122, 60, "rest") "]},"
                    KIND_STEP(115, 138, 180, "recovery") "," KIND_STEP(115, 138, 600, "cooldown")));
    assert_armed();
    s_workout_id = 0xaa;

    http_fakes_get("/api/workout/plan");

    http_fakes_assert_response(
        "200 OK",
        "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":1.6,\"speed_max_kmh\":11.0,\"steps\":["
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":420,\"kind\":\"warmup\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480,\"kind\":\"interval\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":107,\"hr_high\":122,\"duration_s\":60,\"kind\":\"rest\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":480,\"kind\":\"interval\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":107,\"hr_high\":122,\"duration_s\":60,\"kind\":\"rest\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":180,\"kind\":\"recovery\",\"usual_speed_kmh\":null},"
        "{\"hr_low\":115,\"hr_high\":138,\"duration_s\":600,\"kind\":\"cooldown\",\"usual_speed_kmh\":null}]}");
}

static void test_plan_response_is_the_same_after_workout_end(void)
{
    static const char expected[] =
        "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":1.6,\"speed_max_kmh\":11.0,\"steps\":["
        "{\"hr_low\":138,\"hr_high\":148,\"duration_s\":180,\"kind\":null,\"usual_speed_kmh\":9.6}]}";
    harness_load_memory_point((speed_point_t){ .hr_bpm = 140.0f, .speed_kmh = 9.0f });
    post_start(PLAN(STEP(138, 148, 180)));
    assert_armed();
    s_workout_id = 0xaa;
    harness_feed_standing(9.5f, 0);
    harness_feed_moving(9.5f, 0);
    TEST_ASSERT_EQUAL_INT(WORKOUT_RUNNING, harness_status().state);

    http_fakes_get("/api/workout/plan");
    http_fakes_assert_response("200 OK", expected);

    for (int second = 0; second < 180; second++) harness_feed_moving(9.5f, 142);
    TEST_ASSERT_EQUAL_INT(WORKOUT_FINISHED, harness_status().state);

    http_fakes_get("/api/workout/plan");
    http_fakes_assert_response("200 OK", expected);
    // Without a new point in the memory the same response would prove nothing
    hr_speed_memory_t memory;
    TEST_ASSERT_TRUE(workout_take_unsaved_memory(&harness.workout, &memory));
}

static int count_occurrences(const char *text, const char *fragment)
{
    int count = 0;
    for (const char *found = strstr(text, fragment); found; found = strstr(found + strlen(fragment), fragment)) {
        count++;
    }
    return count;
}

static void test_plan_of_64_steps_is_sent(void)
{
    static const char expected_start[] =
        "{\"id\":\"00000000000000aa\",\"speed_min_kmh\":1.6,\"speed_max_kmh\":11.0,\"steps\":[";
    harness_load_memory_point((speed_point_t){ .hr_bpm = 140.0f, .speed_kmh = 9.0f });
    post_start(PLAN("{\"repeat\":64,\"steps\":[" KIND_STEP(138, 148, 100, "recovery") "]}"));
    assert_armed();
    s_workout_id = 0xaa;

    http_fakes_get("/api/workout/plan");

    TEST_ASSERT_EQUAL_STRING("200 OK", http_fakes_status());
    const char *body = http_fakes_body();
    TEST_ASSERT_EQUAL_STRING_LEN(expected_start, body, strlen(expected_start));
    TEST_ASSERT_EQUAL_STRING("]}", body + strlen(body) - 2);
    TEST_ASSERT_EQUAL_INT(64, count_occurrences(body, "\"kind\":\"recovery\",\"usual_speed_kmh\":9.6"));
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

    assert_trace_downloaded(TRACE_URI, expected);
    assert_trace_downloaded(TRACE_URI "?from=0", expected);
}

static void test_trace_from_row_holds_that_row_and_later(void)
{
    record_trace_rows(100);

    assert_trace_downloaded(TRACE_URI "?from=98",
                            TRACE_HEADER
                            "495,running,124,,0.00,,115,138,,,1,\n"
                            "500,running,124,,0.00,,115,138,,,1,\n");
}

static void test_trace_from_past_last_row_holds_header_only(void)
{
    record_trace_rows(100);

    assert_trace_downloaded(TRACE_URI "?from=100", TRACE_HEADER);
    assert_trace_downloaded(TRACE_URI "?from=65535", TRACE_HEADER);
}

static void test_invalid_trace_query_is_refused(void)
{
    static const char *const uris[] = {
        TRACE_URI "?from=abc",
        TRACE_URI "?from=-1",
        TRACE_URI "?from=65536",
        TRACE_URI "?from=",
        TRACE_URI "?from",
        TRACE_URI "?from=1.5",
        TRACE_URI "?from=1xyz",
        TRACE_URI "?from=000001",
        TRACE_URI "?from=2&from=5",
        TRACE_URI "?from&from=5",
        TRACE_URI "?from=2&x=1",
        TRACE_URI "?x=1",
    };
    record_trace_rows(100);

    for (size_t i = 0; i < COUNT(uris); i++) {
        get_trace_at(uris[i]);

        assert_response("400 Bad Request", "{\"error\":\"invalid_from\"}", uris[i]);
        TEST_ASSERT_EQUAL_size_t_MESSAGE(0, s_sendstr_calls, uris[i]);
        TEST_ASSERT_FALSE_MESSAGE(s_download_ended, uris[i]);
    }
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
    RUN_TEST(test_body_of_6144_bytes_is_accepted);
    RUN_TEST(test_empty_body_is_invalid_workout);
    RUN_TEST(test_cut_body_starts_nothing);
    RUN_TEST(test_repeated_timeouts_reject_body);
    RUN_TEST(test_invalid_ranges_are_refused_when_idle);
    RUN_TEST(test_error_order);
    RUN_TEST(test_status_holds_workout_id);
    RUN_TEST(test_plan_without_workout_is_not_found);
    RUN_TEST(test_plan_of_started_workout_is_sent);
    RUN_TEST(test_plan_of_started_workout_keeps_step_kinds);
    RUN_TEST(test_plan_response_is_the_same_after_workout_end);
    RUN_TEST(test_plan_of_64_steps_is_sent);
    RUN_TEST(test_trace_download_holds_every_row);
    RUN_TEST(test_trace_from_row_holds_that_row_and_later);
    RUN_TEST(test_trace_from_past_last_row_holds_header_only);
    RUN_TEST(test_invalid_trace_query_is_refused);
    RUN_TEST(test_empty_trace_download_holds_header_only);
    RUN_TEST(test_trace_read_without_rows_aborts_download);
    RUN_TEST(test_failed_chunk_send_aborts_download);
    return UNITY_END();
}
