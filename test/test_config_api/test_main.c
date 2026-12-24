// HTTP API of the settings; setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_config_api
#include <stdio.h>
#include <unity.h>
#include "http_fakes.h"

// The ESP layer is built against the stand-in headers of test/support/idf
#include "../../components/web_server/http_api.c"
#include "../../components/web_server/config_api.c"

#define SSID_SETTINGS "{\"wifi_ssid\":\"dom\"}"
#define SSID_SETTINGS_LENGTH 19

// --- Settings fakes ---

static int s_apply_calls;
static settings_update_t s_applied_update;
static settings_result_t s_apply_result;

treadlink_config_t settings_get(void)
{
    return (treadlink_config_t){0};
}

bool settings_ota_enabled(void)
{
    return false;
}

settings_result_t settings_apply(const settings_update_t *update, bool workout_active)
{
    (void)workout_active;
    s_apply_calls++;
    s_applied_update = *update;
    return s_apply_result;
}

// --- Workout fake ---

bool workout_service_is_idle(void)
{
    return true;
}

// --- Fixtures ---

void setUp(void)
{
    http_fakes_reset();
    s_apply_calls = 0;
    s_applied_update = (settings_update_t){0};
    s_apply_result = (settings_result_t){.status = SETTINGS_OK};

    config_api_register(NULL);
}

void tearDown(void)
{
}

static void post_settings(const char *body)
{
    http_fakes_post("/api/config", body);
}

static void post_settings_in_parts(size_t content_len, const int *reads, size_t read_count)
{
    http_fakes_request_t request = {
        .uri = "/api/config", .method = HTTP_POST, .body = SSID_SETTINGS, .content_len = content_len,
        .reads = reads, .read_count = read_count,
    };
    http_fakes_call(&request);
}

static void post_padded_settings(int length)
{
    char body[1024];
    snprintf(body, sizeof(body), "%-*s", length, SSID_SETTINGS);
    post_settings(body);
}

static void assert_response(const char *status, const char *body)
{
    TEST_ASSERT_EQUAL_STRING(status, http_fakes_status());
    TEST_ASSERT_EQUAL_STRING(body, http_fakes_body());
}

// --- Tests ---

void test_both_config_routes_are_registered(void)
{
    http_fakes_reset();

    TEST_ASSERT_EQUAL_INT(ESP_OK, config_api_register(NULL));
    TEST_ASSERT_EQUAL_size_t(2, http_fakes_route_count());
}

void test_settings_in_parts_are_applied(void)
{
    const int reads[] = {5, HTTPD_SOCK_ERR_TIMEOUT, 14};

    post_settings_in_parts(SSID_SETTINGS_LENGTH, reads, 3);

    assert_response("200 OK", "{\"status\":\"saved\"}");
    TEST_ASSERT_EQUAL_INT(1, s_apply_calls);
    TEST_ASSERT_TRUE(s_applied_update.has_wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("dom", s_applied_update.wifi_ssid);
}

void test_settings_size_limit(void)
{
    post_padded_settings(767);
    assert_response("200 OK", "{\"status\":\"saved\"}");
    TEST_ASSERT_EQUAL_INT(1, s_apply_calls);

    s_apply_calls = 0;
    post_padded_settings(768);
    assert_response("413 Content Too Large", "{\"error\":\"body_too_large\"}");
    TEST_ASSERT_EQUAL_INT(0, s_apply_calls);
}

void test_cut_settings_are_not_applied(void)
{
    const int reads[] = {19, 0};

    post_settings_in_parts(SSID_SETTINGS_LENGTH + 5, reads, 2);

    assert_response("400 Bad Request", "{\"error\":\"incomplete_body\"}");
    TEST_ASSERT_EQUAL_INT(0, s_apply_calls);
}

void test_wifi_change_restarts(void)
{
    s_apply_result.wifi_changed = true;

    post_settings(SSID_SETTINGS);

    assert_response("200 OK", "{\"status\":\"saved\",\"restart\":true}");
    TEST_ASSERT_EQUAL_INT(1, http_fakes_restarts());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_both_config_routes_are_registered);
    RUN_TEST(test_settings_in_parts_are_applied);
    RUN_TEST(test_settings_size_limit);
    RUN_TEST(test_cut_settings_are_not_applied);
    RUN_TEST(test_wifi_change_restarts);
    return UNITY_END();
}
