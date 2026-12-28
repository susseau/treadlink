#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "settings.h"
#include "led_status.h"
#include "device_status_reader.h"
#include "event_log.h"
#include "ble_common.h"
#include "ble_ftms_client.h"
#include "ftms_cmd.h"
#include "ble_rsc_server.h"
#include "telemetry_service.h"
#include "wifi_manager.h"
#include "web_server.h"
#include "image_confirmation.h"
#include "workout_service.h"

static const char *TAG = "treadlink";

// --- Callbacks ---

static void update_led_state(void)
{
    device_status_t status = device_status_read();
    led_status_set(device_status_led(&status));
}

static void on_simulated_data(const ftms_treadmill_data_t *ftms)
{
    telemetry_sample_t sample = telemetry_service_on_simulation(ftms);
    rsc_server_notify(&sample.rsc);
}

// Only real treadmill packets confirm commands; /api/simulate uses on_simulated_data
static void on_ble_treadmill_data(const ftms_treadmill_data_t *ftms)
{
    telemetry_sample_t sample = telemetry_service_on_ftms(ftms);
    rsc_server_notify(&sample.rsc);
    // The sample shows incline 0 also when the packet has none, so incline comes from the packet
    const cmdq_telemetry_t telemetry = {
        .speed_kmh = sample.speed_kmh,
        .belt_stopped = sample.belt_stopped,
        .has_incline = ftms->has_incline,
        .incline_01pct = ftms->incline_01pct,
    };
    ftms_cmd_on_telemetry(&telemetry);
    workout_service_on_telemetry(ftms, sample.speed_kmh);
}

// Listening for the treadmill does not count: it can last for hours, and Garmin must find the
// footpod all that time
static bool is_central_busy(ftms_state_t state)
{
    return state == FTMS_STATE_SCANNING;
}

static void on_treadmill_state(ftms_state_t state)
{
    rsc_server_on_central_state(is_central_busy(state));
}

static void on_treadmill_connection(bool connected)
{
    ESP_LOGI(TAG, "Treadmill %s", connected ? "connected" : "disconnected");
    event_log(connected ? 'I' : 'W', "Treadmill %s", connected ? "connected" : "disconnected");
    // Auto-reconnect keeps the distance: a treadmill without an odometer would drop it to 0 mid-run
    if (connected && ftms_client_connection_is_new()) {
        telemetry_service_reset_distance();
    }
    if (!connected) {
        ftms_cmd_on_disconnect();
        workout_service_on_disconnect();
        telemetry_service_forget_sample();
    }
    update_led_state();
}

static void on_garmin_connection(bool connected)
{
    update_led_state();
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
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

// --- Main ---

// HTTP handlers call workout_service, and its stop clears the ftms_cmd queue,
// so both must exist before the server accepts requests
static void start_web_server(void)
{
    web_server_set_simulate_callback(on_simulated_data);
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

    event_log('I', "Auto-connecting to %s", config.treadmill_addr);
    ftms_client_connect(addr, config.treadmill_addr_type);
}

// Advertising stops when the host resets, so it returns on every sync. The
// FTMS client re-establishes the treadmill link itself after a reset
// (disconnect -> retry), and a second connect would interfere with it.
static void on_ble_ready(void)
{
    static bool first_sync = true;

    ftms_client_resend_state();
    if (!first_sync) return;

    first_sync = false;
    auto_connect_saved_treadmill();
}

void app_main(void)
{
    ESP_LOGI(TAG, "TreadLink starting...");
    event_log('I', "TreadLink starting");

    // NVS + config
    ESP_ERROR_CHECK(settings_init());
    treadlink_config_t config = settings_get();

    // LED
    ESP_ERROR_CHECK(led_status_init());
    led_status_set(LED_STATE_NO_CONNECTION);

    // WiFi
    esp_err_t err = wifi_manager_start(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "WiFi start failed: %s", esp_err_to_name(err));
    }

    telemetry_service_init();
    start_web_server();

    // BLE: configure stack, register all services, then start host
    ESP_ERROR_CHECK(ble_common_init());
    ESP_ERROR_CHECK(rsc_server_init(on_garmin_connection));
    ESP_ERROR_CHECK(ftms_client_init(on_ble_treadmill_data, on_treadmill_connection));
    ftms_client_set_state_cb(on_treadmill_state);
    ble_host_start(on_ble_ready);

    // Watchdog task — monitors system health
    xTaskCreate(watchdog_task, "watchdog", 2048, NULL, 1, NULL);

    image_confirmation_start();
    event_log('I', "TreadLink ready");
    ESP_LOGI(TAG, "TreadLink ready!");
}
