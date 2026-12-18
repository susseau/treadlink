#include "ota_api.h"
#include "http_json.h"
#include "config_store.h"
#include "config_model.h"
#include "workout_service.h"
#include "event_log.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include <stdbool.h>
#include <sys/param.h>

static const char *TAG = "ota_api";

#define OTA_CHUNK_SIZE 4096
// httpd_req_recv waits recv_wait_timeout (5 s) per try; a longer stall aborts the upload
#define OTA_MAX_RECV_TIMEOUTS 3
#define OTA_TOKEN_HEADER "X-OTA-Token"
// One byte over the longest valid token: a longer header is truncated to a non-matching length
#define OTA_TOKEN_HEADER_BUF (OTA_TOKEN_MAX_LEN + 2)

// Static: the httpd task stack is 6 KB and the server runs one handler at a time
static char s_chunk[OTA_CHUNK_SIZE];

// ESP_ERR_TIMEOUT when the client stalls or closes the connection before content_len bytes
static esp_err_t receive_image(httpd_req_t *req, esp_ota_handle_t handle)
{
    size_t remaining = req->content_len;
    int timeouts = 0;
    while (remaining > 0) {
        int len = httpd_req_recv(req, s_chunk, MIN(remaining, sizeof(s_chunk)));
        if (len == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= OTA_MAX_RECV_TIMEOUTS) {
            continue;
        }
        if (len <= 0) {
            return ESP_ERR_TIMEOUT;
        }
        esp_err_t err = esp_ota_write(handle, s_chunk, (size_t)len);
        if (err != ESP_OK) {
            return err;
        }
        remaining -= (size_t)len;
        timeouts = 0;
    }
    return ESP_OK;
}

// Sequential writes erase sector by sector, so no long erase blocks the CPU up front
static esp_err_t write_image(httpd_req_t *req, const esp_partition_t *target)
{
    esp_ota_handle_t handle;
    esp_err_t err = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = receive_image(req, handle);
    if (err != ESP_OK) {
        esp_ota_abort(handle);
        return err;
    }
    // esp_ota_end validates the image and frees the handle in every case
    err = esp_ota_end(handle);
    if (err != ESP_OK) {
        return err;
    }
    return esp_ota_set_boot_partition(target);
}

static esp_err_t send_write_error(httpd_req_t *req, esp_err_t err)
{
    ESP_LOGE(TAG, "Firmware update failed: %s", esp_err_to_name(err));
    event_log('E', "Firmware update failed: %s", esp_err_to_name(err));
    if (err == ESP_ERR_OTA_VALIDATE_FAILED) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_image\"}");
    }
    if (err == ESP_ERR_TIMEOUT) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"upload_failed\"}");
    }
    return http_json_send(req, "500 Internal Server Error", "{\"error\":\"flash_failed\"}");
}

// Sends 403 (no token set) or 401 (wrong or missing token) and returns true when it rejected the request
static bool reject_unauthorized(httpd_req_t *req)
{
    char stored[OTA_TOKEN_MAX_LEN + 1];
    config_store_load_ota_token(stored, sizeof(stored));
    if (stored[0] == '\0') {
        http_json_send(req, "403 Forbidden", "{\"error\":\"ota_disabled\"}");
        return true;
    }

    char given[OTA_TOKEN_HEADER_BUF] = "";
    httpd_req_get_hdr_value_str(req, OTA_TOKEN_HEADER, given, sizeof(given));
    if (!config_model_ota_token_matches(stored, given)) {
        event_log('W', "Firmware update rejected: wrong token");
        http_json_send(req, "401 Unauthorized", "{\"error\":\"invalid_token\"}");
        return true;
    }
    return false;
}

static esp_err_t handler_ota(httpd_req_t *req)
{
    if (reject_unauthorized(req)) {
        return ESP_OK;
    }
    // A restart mid-workout would drop the treadmill control while the belt keeps running
    if (!workout_service_is_idle()) {
        return http_json_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    }
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (target == NULL) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"no_ota_partition\"}");
    }
    if (req->content_len == 0 || req->content_len > target->size) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_size\"}");
    }

    event_log('I', "Firmware update started (%u bytes)", (unsigned)req->content_len);
    esp_err_t err = write_image(req, target);
    if (err != ESP_OK) {
        return send_write_error(req, err);
    }
    event_log('I', "Firmware updated, restarting...");
    return http_json_send_restart(req, "{\"status\":\"updated\",\"restart\":true}");
}

static const httpd_uri_t uri_ota = {
    .uri = "/api/ota", .method = HTTP_POST, .handler = handler_ota
};

esp_err_t ota_api_register(httpd_handle_t server)
{
    return httpd_register_uri_handler(server, &uri_ota);
}
