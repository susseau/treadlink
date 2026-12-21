#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory
#include "../../components/web_server/treadmill_api.c"

#define CONNECT_A_REQUEST "{\"addr\":\"66:55:44:33:22:11\",\"addr_type\":0,\"name\":\"A\"}"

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

static void post(const char *uri, const char *request_text)
{
    s_request_text = request_text;
    for (size_t i = 0; i < s_route_count; i++) {
        if (strcmp(s_routes[i]->uri, uri) == 0 && s_routes[i]->method == HTTP_POST) {
            httpd_req_t req = {0};
            s_routes[i]->handler(&req);
            return;
        }
    }
    TEST_FAIL_MESSAGE("no POST route for the uri");
}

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

static int s_saved_callback_calls;

static void count_saved_callback(const char *name, const char *addr)
{
    (void)name;
    (void)addr;
    s_saved_callback_calls++;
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

esp_err_t ftms_client_reconnect_now(void)
{
    return ESP_OK;
}

const ftms_scan_result_t *ftms_client_get_scan_results(uint8_t *count)
{
    *count = 0;
    return NULL;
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
    s_save_calls = 0;
    s_saved_addr[0] = '\0';
    s_saved_addr_type = 0xFF;
    s_saved_name[0] = '\0';
    s_saved_callback_calls = 0;
    s_connect_result = ESP_OK;
    s_scan_result = ESP_OK;

    treadmill_api_register(NULL, count_saved_callback);
}

void tearDown(void)
{
}

// --- Tests ---

void test_refused_connect_keeps_saved_target(void)
{
    s_connect_result = ESP_FAIL;

    post("/api/connect", CONNECT_A_REQUEST);

    TEST_ASSERT_EQUAL_STRING("500 Internal Server Error", s_response_status);
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"connect_failed\"}", s_response_body);
    TEST_ASSERT_EQUAL_INT(0, s_save_calls);
    TEST_ASSERT_EQUAL_INT(0, s_saved_callback_calls);
}

void test_accepted_connect_saves_target(void)
{
    s_connect_result = ESP_OK;

    post("/api/connect", CONNECT_A_REQUEST);

    TEST_ASSERT_EQUAL_STRING("200 OK", s_response_status);
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"connecting\"}", s_response_body);
    TEST_ASSERT_EQUAL_INT(1, s_save_calls);
    TEST_ASSERT_EQUAL_STRING("66:55:44:33:22:11", s_saved_addr);
    TEST_ASSERT_EQUAL_UINT8(0, s_saved_addr_type);
    TEST_ASSERT_EQUAL_STRING("A", s_saved_name);
    TEST_ASSERT_EQUAL_INT(1, s_saved_callback_calls);
}

void test_accepted_scan_reports_scanning(void)
{
    s_scan_result = ESP_OK;

    post("/api/scan", NULL);

    TEST_ASSERT_EQUAL_STRING("200 OK", s_response_status);
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"scanning\"}", s_response_body);
    TEST_ASSERT_NULL(strstr(s_response_body, "scan_failed"));
}

void test_scan_with_treadmill_connected_reports_conflict(void)
{
    s_scan_result = ESP_ERR_INVALID_STATE;

    post("/api/scan", NULL);

    TEST_ASSERT_EQUAL_STRING("409 Conflict", s_response_status);
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"treadmill_connected\"}", s_response_body);
    TEST_ASSERT_NULL(strstr(s_response_body, "scan_failed"));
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
