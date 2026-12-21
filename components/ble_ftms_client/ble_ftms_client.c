#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "ftms_gatt.h"
#include "ftms_listen.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"

static const char *TAG = "ftms_client";

static ftms_conn_cb_t s_conn_cb;

// Connection
static uint16_t s_conn_handle;
static TimerHandle_t s_discovery_timer;
static volatile bool s_new_session; // set by ftms_client_connect, cleared once the connection is reported
static volatile uint32_t s_connect_count; // successful connections, lets a refused connect see one it raced
// Guards s_new_session and s_connect_count: the HTTP/main task and the NimBLE host task share them
static portMUX_TYPE s_session_mux = portMUX_INITIALIZER_UNLOCKED;
#define DISCOVERY_TIMEOUT_MS  10000

void ftms_client_discovery_done(void)
{
    xTimerStop(s_discovery_timer, 0);
}

// Discovery timeout — disconnect if stuck in discovery/subscribe
static void discovery_timeout_cb(TimerHandle_t timer)
{
    ftms_state_t state = ftms_client_get_state();
    if (state >= FTMS_STATE_DISCOVERING && state <= FTMS_STATE_SUBSCRIBING) {
        ESP_LOGW(TAG, "GATT discovery timed out, disconnecting");
        ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    }
}

// GAP event handler
static int ftms_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            ftms_client_set_state(FTMS_STATE_DISCOVERING);
            ftms_listen_on_connected();
            xTimerStart(s_discovery_timer, 0);
            ESP_LOGI(TAG, "Connected to treadmill (handle=%d)", s_conn_handle);

            // Request faster supervision timeout (4s) for quicker dropout detection
            struct ble_gap_upd_params conn_params = {
                .itvl_min = 24,             // 30ms
                .itvl_max = 40,             // 50ms
                .latency = 0,
                .supervision_timeout = 400, // 4 seconds (vs default ~20s)
                .min_ce_len = 0,
                .max_ce_len = 0,
            };
            ble_gap_update_params(s_conn_handle, &conn_params);

            ftms_gatt_start(s_conn_handle);

            if (s_conn_cb) s_conn_cb(true);
            // Same critical section as ftms_client_connect, so a refused connect sees this one
            portENTER_CRITICAL(&s_session_mux);
            s_connect_count++;
            s_new_session = false;
            portEXIT_CRITICAL(&s_session_mux);
        } else {
            ftms_listen_on_connect_failed(event->connect.status);
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGW(TAG, "Disconnected from treadmill (reason=%d)", event->disconnect.reason);
        xTimerStop(s_discovery_timer, 0);
        ftms_listen_on_link_lost();
        ftms_gatt_reset();

        if (s_conn_cb) s_conn_cb(false);

        ftms_listen_resume();
        break;

    case BLE_GAP_EVENT_NOTIFY_RX:
        ftms_gatt_on_notify_rx(event);
        break;

    default:
        break;
    }

    return 0;
}

esp_err_t ftms_client_init(ftms_data_cb_t data_cb, ftms_conn_cb_t conn_cb)
{
    s_conn_cb = conn_cb;
    ftms_gatt_init(data_cb);
    ftms_state_init();
    ftms_client_set_state(FTMS_STATE_IDLE);
    ftms_listen_init(ftms_gap_event);

    s_discovery_timer = xTimerCreate("ftms_disc", pdMS_TO_TICKS(DISCOVERY_TIMEOUT_MS),
                                      pdFALSE, NULL, discovery_timeout_cb);

    ESP_LOGI(TAG, "FTMS client initialized");
    return ESP_OK;
}

esp_err_t ftms_client_connect(const uint8_t addr[6], uint8_t addr_type)
{
    portENTER_CRITICAL(&s_session_mux);
    uint32_t connects_before = s_connect_count;
    bool was_new = s_new_session;
    s_new_session = true;
    // A user connect starts a new failure series, not the slow mode of an abandoned one;
    // reset before connecting, so a failure reported meanwhile by NimBLE is not erased
    ftms_listen_reset_series();
    portEXIT_CRITICAL(&s_session_mux);

    esp_err_t err = ftms_listen_start(addr, addr_type);
    if (err != ESP_OK) {
        // A refused connect (e.g. link already up or pending) keeps the flag of the earlier one,
        // unless that earlier connection was reported meanwhile
        portENTER_CRITICAL(&s_session_mux);
        s_new_session = (s_connect_count == connects_before) ? was_new : false;
        portEXIT_CRITICAL(&s_session_mux);
    }
    return err;
}

bool ftms_client_connection_is_new(void)
{
    return s_new_session;
}

esp_err_t ftms_client_terminate_link(void)
{
    int rc = ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    if (rc != 0) {
        ESP_LOGE(TAG, "Disconnect failed: %d", rc);
        return ESP_FAIL;
    }
    return ESP_OK;
}
