// HTTP API of the treadmill connection; setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_treadmill_api
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "http_fakes.h"

// The ESP layer is built against the stand-in headers of test/support/idf
#include "../../components/web_server/http_api.c"
#include "../../components/web_server/treadmill_api.c"

#define CONNECT_A_REQUEST "{\"addr\":\"66:55:44:33:22:11\",\"addr_type\":0,\"name\":\"A\"}"

// --- Settings fake ---

static int s_save_calls;
static char s_saved_addr[CONFIG_MAC_TEXT_SIZE];
static uint8_t s_saved_addr_type;
static char s_saved_name[32];

settings_status_t settings_save_treadmill(const settings_treadmill_t *treadmill)
{
    s_save_calls++;
    snprintf(s_saved_addr, sizeof(s_saved_addr), "%s", treadmill->addr);
    s_saved_addr_type = treadmill->addr_type;
    snprintf(s_saved_name, sizeof(s_saved_name), "%s", treadmill->name);
    return SETTINGS_OK;
}

// --- FTMS client fakes ---

static esp_err_t s_connect_result;
static esp_err_t s_scan_result;

esp_err_t ftms_client_connect(const uint8_t addr[6], uint8_t addr_type)
{
    (void)addr;
    (void)addr_type;
    return s_connect_result;
}

esp_err_t ftms_client_scan_start(void)
{
    return s_scan_result;
}

esp_err_t ftms_client_disconnect(void)
{
    return ESP_OK;
}

const ftms_scan_result_t *ftms_client_get_scan_results(uint8_t *count)
{
    *count = 0;
    return NULL;
}

// --- Fixtures ---

void setUp(void)
{
    http_fakes_reset();
    s_save_calls = 0;
    s_saved_addr[0] = '\0';
    s_saved_addr_type = 0xFF;
    s_saved_name[0] = '\0';
    s_connect_result = ESP_OK;
    s_scan_result = ESP_OK;

    treadmill_api_register(NULL);
}

void tearDown(void)
{
}

// --- Tests ---

void test_refused_connect_keeps_saved_target(void)
{
    s_connect_result = ESP_FAIL;

    http_fakes_post("/api/connect", CONNECT_A_REQUEST);

    TEST_ASSERT_EQUAL_STRING("500 Internal Server Error", http_fakes_status());
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"connect_failed\"}", http_fakes_body());
    TEST_ASSERT_EQUAL_INT(0, s_save_calls);
}

void test_accepted_connect_saves_target(void)
{
    s_connect_result = ESP_OK;

    http_fakes_post("/api/connect", CONNECT_A_REQUEST);

    TEST_ASSERT_EQUAL_STRING("200 OK", http_fakes_status());
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"connecting\"}", http_fakes_body());
    TEST_ASSERT_EQUAL_INT(1, s_save_calls);
    TEST_ASSERT_EQUAL_STRING("66:55:44:33:22:11", s_saved_addr);
    TEST_ASSERT_EQUAL_UINT8(0, s_saved_addr_type);
    TEST_ASSERT_EQUAL_STRING("A", s_saved_name);
}

void test_accepted_scan_reports_scanning(void)
{
    s_scan_result = ESP_OK;

    http_fakes_post("/api/scan", NULL);

    TEST_ASSERT_EQUAL_STRING("200 OK", http_fakes_status());
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"scanning\"}", http_fakes_body());
    TEST_ASSERT_NULL(strstr(http_fakes_body(), "scan_failed"));
}

void test_scan_with_treadmill_connected_reports_conflict(void)
{
    s_scan_result = ESP_ERR_INVALID_STATE;

    http_fakes_post("/api/scan", NULL);

    TEST_ASSERT_EQUAL_STRING("409 Conflict", http_fakes_status());
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"treadmill_connected\"}", http_fakes_body());
    TEST_ASSERT_NULL(strstr(http_fakes_body(), "scan_failed"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_refused_connect_keeps_saved_target);
    RUN_TEST(test_accepted_connect_saves_target);
    RUN_TEST(test_accepted_scan_reports_scanning);
    RUN_TEST(test_scan_with_treadmill_connected_reports_conflict);
    return UNITY_END();
}
