// HTTP API of the treadmill control; setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_control_api
#include <stdio.h>
#include <unity.h>
#include "http_fakes.h"

// The ESP layer is built against the stand-in headers of test/support/idf
#include "../../components/web_server/http_api.c"
#include "../../components/web_server/control_api.c"

#define FLOAT_TOLERANCE 0.001f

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

// --- Settings fake ---

treadlink_config_t settings_get(void)
{
    return (treadlink_config_t){.speed_min_kmh = 1.6f, .speed_max_kmh = 11.0f};
}

// --- Fixtures ---

void setUp(void)
{
    http_fakes_reset();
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

static void post_control(const char *request_text)
{
    http_fakes_post("/api/control", request_text);
}

static void post_padded_start(int length)
{
    char body[160];
    snprintf(body, sizeof(body), "%-*s", length, "{\"action\":\"start\"}");
    post_control(body);
}

static void assert_response(const char *status, const char *body)
{
    TEST_ASSERT_EQUAL_STRING(status, http_fakes_status());
    TEST_ASSERT_EQUAL_STRING(body, http_fakes_body());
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

void test_body_size_limit_of_control(void)
{
    post_padded_start(127);
    assert_response("200 OK", "{\"status\":\"ok\"}");
    TEST_ASSERT_EQUAL_INT(1, s_start_calls);

    s_start_calls = 0;
    post_padded_start(128);
    assert_response("413 Content Too Large", "{\"error\":\"body_too_large\"}");
    assert_nothing_sent();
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
    RUN_TEST(test_body_size_limit_of_control);
    return UNITY_END();
}
