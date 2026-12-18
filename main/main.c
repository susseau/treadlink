#include <string.h>
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "settings.h"
#include "led_status.h"
#include "app_log.h"
#include "ble_common.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "ble_rsc_server.h"
#include "telemetry_service.h"
#include "wifi_manager.h"
#include "web_server.h"
#include "workout_service.h"

static const char *TAG = "treadlink";

// --- Callbacks ---

static void rsc_log_handler(char level, const char *msg)
{
    web_log(level, "%s", msg);
}

static void update_led_state(void)
{
    bool tm = ftms_client_is_connected();
    bool gm = rsc_server_is_connected();
    ftms_state_t ftms_state = ftms_client_get_state();

    if (tm && gm) {
        led_status_set(LED_STATE_BOTH_CONNECTED);
    } else if (tm) {
        led_status_set(LED_STATE_TREADMILL_ONLY);
    } else if (ftms_state == FTMS_STATE_SCANNING) {
        led_status_set(LED_STATE_SCANNING);
    } else if (ftms_state == FTMS_STATE_CONNECTING || ftms_state == FTMS_STATE_RECONNECTING) {
        led_status_set(LED_STATE_SCANNING); // fast blink while connecting
    } else {
        led_status_set(LED_STATE_NO_CONNECTION);
    }
}

static telemetry_sample_t publish_telemetry(const ftms_treadmill_data_t *ftms)
{
    telemetry_sample_t sample = telemetry_service_on_ftms(ftms);
    rsc_server_notify(&sample.rsc);
    web_server_update_data(&sample,
                           ftms_client_is_connected(),
                           rsc_server_is_connected());
    return sample;
}

static void on_treadmill_data(const ftms_treadmill_data_t *ftms)
{
    publish_telemetry(ftms);
}

// Only real treadmill packets confirm commands; /api/simulate uses on_treadmill_data
static void on_ble_treadmill_data(const ftms_treadmill_data_t *ftms)
{
    telemetry_sample_t sample = publish_telemetry(ftms);
    ftms_cmd_on_telemetry(sample.speed_kmh, ftms->elapsed_s);
    workout_service_on_telemetry(ftms, sample.speed_kmh);
}

static void restart_rsc_adv_if_needed(void)
{
    // FTMS operations (scan, connect, reconnect) stop BLE advertising.
    // Restart RSC advertising so Garmin can still discover/connect.
    // Don't restart during active scan/connect — it would cancel the GAP procedure.
    ftms_state_t state = ftms_client_get_state();
    if (!rsc_server_is_connected() &&
        state != FTMS_STATE_SCANNING &&
        state != FTMS_STATE_CONNECTING) {
        rsc_server_start_advertising();
    }
}

static void on_treadmill_connection(bool connected)
{
    ESP_LOGI(TAG, "Treadmill %s", connected ? "connected" : "disconnected");
    web_log(connected ? 'I' : 'W', "Treadmill %s", connected ? "connected" : "disconnected");
    // Auto-reconnect keeps the distance: a treadmill without an odometer would drop it to 0 mid-run
    if (connected && ftms_client_connection_is_new()) {
        telemetry_service_reset_distance();
    }
    if (!connected) {
        ftms_cmd_on_disconnect();
        workout_service_on_disconnect();
    }
    update_led_state();
    web_server_set_connection_status(ftms_client_is_connected(), rsc_server_is_connected());
    restart_rsc_adv_if_needed();
}

static void on_garmin_connection(bool connected)
{
    update_led_state();
    web_server_set_connection_status(ftms_client_is_connected(), rsc_server_is_connected());
}

// --- Watchdog task ---
// Periodically feeds the task watchdog and updates LED state.
// If any task hangs, the hardware watchdog triggers a clean reboot.

static void watchdog_task(void *arg)
{
    esp_task_wdt_add(NULL);

    while (1) {
        esp_task_wdt_reset();
        update_led_state();
        restart_rsc_adv_if_needed();
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

// --- Main ---

// HTTP handlers call workout_service, and its stop clears the ftms_cmd queue,
// so both must exist before the server accepts requests
static void start_web_server(void)
{
    app_log_set_sink(web_log);
    ESP_ERROR_CHECK(web_server_init());
    web_server_set_simulate_callback(on_treadmill_data);
    ESP_ERROR_CHECK(ftms_cmd_init());
    ESP_ERROR_CHECK(workout_service_init());
    ESP_ERROR_CHECK(web_server_start());
}

static void auto_connect_saved_treadmill(void)
{
    treadlink_config_t config = settings_get();
    if (!config.auto_connect || config.treadmill_addr[0] == '\0') return;

    uint8_t addr[6];
    if (!config_model_parse_mac(config.treadmill_addr, addr)) return;

    web_log('I', "Auto-connecting to %s", config.treadmill_addr);
    ftms_client_connect(addr, config.treadmill_addr_type);
}

// A new OTA image stays pending until it proves it works; a reset before that rolls it back
#define IMAGE_TRIAL_RUN_MS 30000          // a crash shortly after boot still rolls back
#define IMAGE_NETWORK_DEADLINE_MS 120000  // an image that cannot reach the network is dropped
#define IMAGE_CHECK_INTERVAL_MS 1000

static bool is_image_pending(void)
{
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK
        && state == ESP_OTA_IMG_PENDING_VERIFY;
}

// The next update arrives over the network: in STA mode that needs an IP from the router,
// in AP mode the device is the network
static bool is_network_ready(void)
{
    return settings_get().wifi_mode == 0 || wifi_manager_is_connected();
}

static void confirm_image_task(void *arg)
{
    for (int waited_ms = 0; ; waited_ms += IMAGE_CHECK_INTERVAL_MS) {
        vTaskDelay(pdMS_TO_TICKS(IMAGE_CHECK_INTERVAL_MS));
        if (waited_ms >= IMAGE_TRIAL_RUN_MS && is_network_ready()) {
            break;
        }
        if (waited_ms >= IMAGE_NETWORK_DEADLINE_MS) {
            ESP_LOGE(TAG, "No network with the new firmware, rolling back");
            esp_ota_mark_app_invalid_rollback_and_reboot();
        }
    }
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Firmware confirmation failed: %s", esp_err_to_name(err));
    } else {
        web_log('I', "Firmware confirmed");
    }
    vTaskDelete(NULL);
}

static void start_image_confirmation(void)
{
    if (is_image_pending()) {
        xTaskCreate(confirm_image_task, "confirm_image", 3072, NULL, 1, NULL);
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "TreadLink starting...");

    // NVS + config
    ESP_ERROR_CHECK(settings_init());
    treadlink_config_t config = settings_get();

    // LED
    ESP_ERROR_CHECK(led_status_init());
    led_status_set(LED_STATE_NO_CONNECTION);

    // WiFi
    wifi_manager_init();
    if (config.wifi_mode == 0) {
        wifi_manager_start_ap();
    } else {
        wifi_manager_start_sta(config.wifi_ssid, config.wifi_pass);
    }
    vTaskDelay(pdMS_TO_TICKS(100)); // brief settle for WiFi AP

    telemetry_service_init(&config);
    start_web_server();

    // BLE: configure stack, register all services, then start host
    ESP_ERROR_CHECK(ble_common_init());
    ESP_ERROR_CHECK(rsc_server_init(on_garmin_connection, rsc_log_handler));
    ESP_ERROR_CHECK(ftms_client_init(on_ble_treadmill_data, on_treadmill_connection));
    ble_common_start();
    vTaskDelay(pdMS_TO_TICKS(200)); // wait for NimBLE host sync
    rsc_server_start_advertising();

    auto_connect_saved_treadmill();

    // Watchdog task — monitors system health
    xTaskCreate(watchdog_task, "watchdog", 2048, NULL, 1, NULL);

    start_image_confirmation();
    web_log('I', "TreadLink ready");
    ESP_LOGI(TAG, "TreadLink ready!");
}
