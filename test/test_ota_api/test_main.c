// HTTP API of the firmware update; setUp resets the fakes, nothing else to clean up.
// Run: pio test -e native -f test_ota_api
#include <string.h>
#include <unity.h>
#include "http_fakes.h"

// The ESP layer is built against the stand-in headers of test/support/idf and this directory
#include "../../components/web_server/http_api.c"
#include "../../components/web_server/ota_api.c"

#define TOKEN "good-token"
#define IMAGE_SIZE 5000
#define PARTITION_SIZE 8192
#define OTA_HANDLE 7

// --- Flash fakes ---

static const esp_partition_t s_partition = { .size = PARTITION_SIZE };
static char s_written[PARTITION_SIZE];
static size_t s_written_length;
static int s_write_calls;
static int s_abort_calls;
static const esp_partition_t *s_boot_partition;
static esp_err_t s_write_result;
static esp_err_t s_end_result;

const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *start_from)
{
    TEST_ASSERT_NULL(start_from);
    return &s_partition;
}

esp_err_t esp_ota_begin(const esp_partition_t *partition, size_t image_size, esp_ota_handle_t *out_handle)
{
    TEST_ASSERT_EQUAL_PTR(&s_partition, partition);
    TEST_ASSERT_EQUAL_size_t(OTA_WITH_SEQUENTIAL_WRITES, image_size);
    *out_handle = OTA_HANDLE;
    return ESP_OK;
}

esp_err_t esp_ota_write(esp_ota_handle_t handle, const void *data, size_t size)
{
    TEST_ASSERT_EQUAL_UINT32(OTA_HANDLE, handle);
    s_write_calls++;
    if (s_write_result != ESP_OK) return s_write_result;

    TEST_ASSERT_TRUE_MESSAGE(size <= sizeof(s_written) - s_written_length, "written past the partition");
    memcpy(s_written + s_written_length, data, size);
    s_written_length += size;
    return ESP_OK;
}

esp_err_t esp_ota_end(esp_ota_handle_t handle)
{
    TEST_ASSERT_EQUAL_UINT32(OTA_HANDLE, handle);
    return s_end_result;
}

esp_err_t esp_ota_abort(esp_ota_handle_t handle)
{
    TEST_ASSERT_EQUAL_UINT32(OTA_HANDLE, handle);
    s_abort_calls++;
    return ESP_OK;
}

esp_err_t esp_ota_set_boot_partition(const esp_partition_t *partition)
{
    s_boot_partition = partition;
    return ESP_OK;
}

// --- Token and workout fakes ---

static const char *s_given_token;

esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *req, const char *field, char *val, size_t val_size)
{
    (void)req;
    TEST_ASSERT_EQUAL_STRING("X-OTA-Token", field);
    TEST_ASSERT_TRUE_MESSAGE(strlen(s_given_token) < val_size, "token longer than the buffer");
    strcpy(val, s_given_token);
    return ESP_OK;
}

bool settings_ota_enabled(void)
{
    return true;
}

bool settings_ota_token_matches(const char *given)
{
    return strcmp(given, TOKEN) == 0;
}

bool workout_service_is_idle(void)
{
    return true;
}

// --- Fixtures ---

static char s_image[IMAGE_SIZE];

void setUp(void)
{
    http_fakes_reset();
    s_written_length = 0;
    s_write_calls = 0;
    s_abort_calls = 0;
    s_boot_partition = NULL;
    s_write_result = ESP_OK;
    s_end_result = ESP_OK;
    s_given_token = TOKEN;
    for (size_t i = 0; i < IMAGE_SIZE; i++) {
        s_image[i] = (char)(i % 251);
    }

    ota_api_register(NULL);
}

void tearDown(void)
{
}

static void upload_in_reads(size_t content_len, const int *reads, size_t read_count)
{
    http_fakes_request_t request = {
        .uri = "/api/ota", .method = HTTP_POST, .body = s_image, .content_len = content_len,
        .reads = reads, .read_count = read_count,
    };
    http_fakes_call(&request);
}

static void upload(size_t content_len)
{
    upload_in_reads(content_len, NULL, 0);
}

static void assert_response(const char *status, const char *body)
{
    TEST_ASSERT_EQUAL_STRING(status, http_fakes_status());
    TEST_ASSERT_EQUAL_STRING(body, http_fakes_body());
}

static void assert_firmware_unchanged(void)
{
    TEST_ASSERT_NULL(s_boot_partition);
    TEST_ASSERT_EQUAL_INT(0, http_fakes_restarts());
}

static void assert_upload_failed(void)
{
    assert_response("400 Bad Request", "{\"error\":\"upload_failed\"}");
    TEST_ASSERT_EQUAL_INT(1, s_abort_calls);
    assert_firmware_unchanged();
}

// --- Tests ---

void test_image_in_parts_is_written_whole(void)
{
    const int reads[] = {3000, HTTPD_SOCK_ERR_TIMEOUT, 2000};

    upload_in_reads(IMAGE_SIZE, reads, 3);

    assert_response("200 OK", "{\"status\":\"updated\",\"restart\":true}");
    TEST_ASSERT_EQUAL_size_t(IMAGE_SIZE, s_written_length);
    TEST_ASSERT_EQUAL_MEMORY(s_image, s_written, IMAGE_SIZE);
    TEST_ASSERT_EQUAL_PTR(&s_partition, s_boot_partition);
    TEST_ASSERT_EQUAL_INT(1, http_fakes_restarts());
}

void test_four_timeouts_abort_upload(void)
{
    const int reads[] = {
        3000, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT, HTTPD_SOCK_ERR_TIMEOUT,
        2000,
    };

    upload_in_reads(IMAGE_SIZE, reads, 6);

    assert_upload_failed();
}

void test_closed_connection_aborts_upload(void)
{
    const int reads[] = {3000, 0};

    upload_in_reads(IMAGE_SIZE, reads, 2);

    assert_upload_failed();
}

void test_failed_write_reports_flash(void)
{
    s_write_result = ESP_FAIL;

    upload(IMAGE_SIZE);

    assert_response("500 Internal Server Error", "{\"error\":\"flash_failed\"}");
    TEST_ASSERT_EQUAL_INT(1, s_abort_calls);
    assert_firmware_unchanged();
}

void test_invalid_image_is_refused(void)
{
    s_end_result = ESP_ERR_OTA_VALIDATE_FAILED;

    upload(IMAGE_SIZE);

    assert_response("400 Bad Request", "{\"error\":\"invalid_image\"}");
    assert_firmware_unchanged();
}

void test_image_size_limits(void)
{
    upload(0);
    assert_response("400 Bad Request", "{\"error\":\"invalid_size\"}");

    upload(8193);
    assert_response("400 Bad Request", "{\"error\":\"invalid_size\"}");

    TEST_ASSERT_EQUAL_INT(0, s_write_calls);
}

void test_wrong_token_is_refused(void)
{
    s_given_token = "wrong-token";

    upload(IMAGE_SIZE);

    assert_response("401 Unauthorized", "{\"error\":\"invalid_token\"}");
    TEST_ASSERT_EQUAL_INT(0, s_write_calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_image_in_parts_is_written_whole);
    RUN_TEST(test_four_timeouts_abort_upload);
    RUN_TEST(test_closed_connection_aborts_upload);
    RUN_TEST(test_failed_write_reports_flash);
    RUN_TEST(test_invalid_image_is_refused);
    RUN_TEST(test_image_size_limits);
    RUN_TEST(test_wrong_token_is_refused);
    return UNITY_END();
}
