#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory
#include "../../components/web_server/control_api.c"

#define FLOAT_TOLERANCE 0.001f

// --- HTTP fakes ---

static const char *s_request_text;
static char s_response_status[64];
static char s_response_body[256];
static const httpd_uri_t *const *s_routes;
static size_t s_route_count;

cJSON *http_json_receive(httpd_req_t *req, char *buf, size_t buf_size)
{
    (void)req;
    (void)buf;
    (void)buf_size;
    return cJSON_Parse(s_request_text);
}

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body)
{
    (void)req;
    snprintf(s_response_status, sizeof(s_response_status), "%s", status);
    snprintf(s_response_body, sizeof(s_response_body), "%s", body);
    return ESP_OK;
}

esp_err_t http_json_send_obj(httpd_req_t *req, const char *status, cJSON *obj)
{
    char *body = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    TEST_ASSERT_NOT_NULL_MESSAGE(body, "response object did not print");
    esp_err_t err = http_json_send(req, status, body);
    cJSON_free(body);
    return err;
}

esp_err_t http_routes_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count)
{
    (void)server;
    s_routes = routes;
    s_route_count = count;
    return ESP_OK;
}

static void post_control(const char *request_text)
{
    s_request_text = request_text;
    for (size_t i = 0; i < s_route_count; i++) {
        if (strcmp(s_routes[i]->uri, "/api/control") == 0 && s_routes[i]->method == HTTP_POST) {
            httpd_req_t req = {0};
            s_routes[i]->handler(&req);
            return;
        }
    }
    TEST_FAIL_MESSAGE("no POST route for /api/control");
}

// --- Treadmill fakes ---

static bool s_has_control;
static esp_err_t s_command_result;
static int s_speed_calls;
static int s_incline_calls;
static int s_start_calls;
static int s_stop_calls;
static float s_sent_speed_kmh;
static cmdq_priority_t s_sent_priority;
static int16_t s_sent_incline_01pct;

bool ftms_cmd_has_control(void)
{
    return s_has_control;
}

bool ftms_client_is_connected(void)
{
    return s_has_control;
}

esp_err_t ftms_cmd_set_speed(float speed_kmh, cmdq_priority_t priority)
{
    s_speed_calls++;
    s_sent_speed_kmh = speed_kmh;
    s_sent_priority = priority;
    return s_command_result;
}

esp_err_t ftms_cmd_set_incline(int16_t incline_01pct)
{
    s_incline_calls++;
    s_sent_incline_01pct = incline_01pct;
    return s_command_result;
}

esp_err_t ftms_cmd_start(void)
{
    s_start_calls++;
    return s_command_result;
}

esp_err_t ftms_cmd_stop(void)
{
    s_stop_calls++;
    return s_command_result;
}

// --- Settings and log fakes ---

treadlink_config_t settings_get(void)
{
    return (treadlink_config_t){.speed_min_kmh = 1.6f, .speed_max_kmh = 11.0f};
}

void event_log(char level, const char *fmt, ...)
{
    (void)level;
    (void)fmt;
}

// --- Fixtures ---

void setUp(void)
{
    s_request_text = NULL;
    s_response_status[0] = '\0';
    s_response_body[0] = '\0';
    s_has_control = true;
    s_command_result = ESP_OK;
    s_speed_calls = 0;
    s_incline_calls = 0;
    s_start_calls = 0;
    s_stop_calls = 0;
    s_sent_speed_kmh = 0.0f;
    s_sent_priority = CMDQ_SAFETY;
    s_sent_incline_01pct = 0;

    control_api_register(NULL);
}

void tearDown(void)
{
}

static void assert_response(const char *status, const char *body)
{
    TEST_ASSERT_EQUAL_STRING(status, s_response_status);
    TEST_ASSERT_EQUAL_STRING(body, s_response_body);
}

static void assert_nothing_sent(void)
{
    TEST_ASSERT_EQUAL_INT(0, s_speed_calls + s_incline_calls + s_start_calls + s_stop_calls);
}

static void assert_rejected(void)
{
    assert_response("400 Bad Request", "{\"error\":\"invalid_command\"}");
    assert_nothing_sent();
}

// --- Tests ---

void test_unknown_action_is_rejected(void)
{
    s_has_control = false;
    post_control("{\"action\":\"noop\"}");
    assert_rejected();
}

void test_missing_action_is_rejected(void)
{
    s_has_control = false;
    post_control("{}");
    assert_rejected();
}

void test_missing_speed_is_rejected(void)
{
    s_has_control = false;
    post_control("{\"action\":\"set_speed\"}");
    assert_rejected();
}

void test_text_incline_is_rejected(void)
{
    s_has_control = false;
    post_control("{\"action\":\"set_incline\",\"incline_pct\":\"2\"}");
    assert_rejected();
}

void test_unknown_action_with_control_sends_nothing(void)
{
    post_control("{\"action\":\"noop\"}");
    assert_rejected();
}

void test_speed_is_sent_within_limits(void)
{
    post_control("{\"action\":\"set_speed\",\"speed_kmh\":14}");
    assert_response("200 OK", "{\"status\":\"ok\"}");
    TEST_ASSERT_EQUAL_INT(1, s_speed_calls);
    TEST_ASSERT_FLOAT_WITHIN(FLOAT_TOLERANCE, 11.0f, s_sent_speed_kmh);
    TEST_ASSERT_EQUAL_INT(CMDQ_NORMAL, s_sent_priority);
}

void test_incline_is_sent_within_limits(void)
{
    post_control("{\"action\":\"set_incline\",\"incline_pct\":20}");
    assert_response("200 OK", "{\"status\":\"ok\"}");
    TEST_ASSERT_EQUAL_INT(1, s_incline_calls);
    TEST_ASSERT_EQUAL_INT16(150, s_sent_incline_01pct);
    TEST_ASSERT_EQUAL_INT(0, s_speed_calls + s_start_calls + s_stop_calls);
}

void test_start_is_sent(void)
{
    post_control("{\"action\":\"start\"}");
    assert_response("200 OK", "{\"status\":\"ok\"}");
    TEST_ASSERT_EQUAL_INT(1, s_start_calls);
    TEST_ASSERT_EQUAL_INT(0, s_speed_calls + s_incline_calls + s_stop_calls);
}

void test_no_control_reports_conflict(void)
{
    s_has_control = false;
    post_control("{\"action\":\"stop\"}");
    assert_response("409 Conflict", "{\"error\":\"no_control\",\"msg\":\"Treadmill control not available\"}");
    assert_nothing_sent();
}

void test_failed_command_reports_conflict(void)
{
    s_command_result = ESP_ERR_INVALID_STATE;
    post_control("{\"action\":\"stop\"}");
    assert_response("409 Conflict", "{\"error\":\"command_failed\"}");
    TEST_ASSERT_EQUAL_INT(1, s_stop_calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_unknown_action_is_rejected);
    RUN_TEST(test_missing_action_is_rejected);
    RUN_TEST(test_missing_speed_is_rejected);
    RUN_TEST(test_text_incline_is_rejected);
    RUN_TEST(test_unknown_action_with_control_sends_nothing);
    RUN_TEST(test_speed_is_sent_within_limits);
    RUN_TEST(test_incline_is_sent_within_limits);
    RUN_TEST(test_start_is_sent);
    RUN_TEST(test_no_control_reports_conflict);
    RUN_TEST(test_failed_command_reports_conflict);
    return UNITY_END();
}
