#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "ftms_gatt.h"
#include "reconnect_policy.h"
#include "event_log.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "ftms_client";

static ftms_conn_cb_t s_conn_cb;

// Connection
static uint16_t s_conn_handle;
static TimerHandle_t s_reconnect_timer;
static TimerHandle_t s_discovery_timer;
static uint8_t s_saved_addr[6];
static uint8_t s_saved_addr_type;
static bool s_should_reconnect;
static reconnect_policy_t s_reconnect_policy;
static uint16_t s_reconnect_attempts;
static bool s_had_working_connection; // true if we were streaming before disconnect
static volatile bool s_new_session; // set by ftms_client_connect, cleared once the connection is reported
static volatile uint32_t s_connect_count; // successful connections, lets a refused connect see one it raced
// Guards s_new_session and s_connect_count: the HTTP/main task and the NimBLE host task share them
static portMUX_TYPE s_session_mux = portMUX_INITIALIZER_UNLOCKED;
#define RECONNECT_FAST_MS     2000    // first attempt after real disconnect
#define DISCOVERY_TIMEOUT_MS  10000

// Forward declarations
static esp_err_t connect_to(const uint8_t addr[6], uint8_t addr_type);
static int ftms_gap_event(struct ble_gap_event *event, void *arg);

// Reconnect task — runs BLE GAP calls on its own stack (not timer service task)
static TaskHandle_t s_reconnect_task_handle;

// The only place that plans the next reconnect attempt
static void schedule_reconnect(uint32_t delay_ms)
{
    ftms_client_set_state(FTMS_STATE_RECONNECTING);
    xTimerChangePeriod(s_reconnect_timer, pdMS_TO_TICKS(delay_ms), 0);
    xTimerStart(s_reconnect_timer, 0);
    ESP_LOGI(TAG, "Reconnect in %lums (attempt %d)", (unsigned long)delay_ms, s_reconnect_attempts + 1);
}

static void schedule_reconnect_after_failure(void)
{
    s_reconnect_attempts++;
    schedule_reconnect(reconnect_policy_after_failure(&s_reconnect_policy, event_log_now_ms()));
}

static void reconnect_task(void *arg)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (s_should_reconnect && ftms_client_get_state() == FTMS_STATE_RECONNECTING) {
            ESP_LOGI(TAG, "Attempting reconnection (attempt %d)...", s_reconnect_attempts + 1);
            event_log('I', "Reconnecting to treadmill (attempt %d)...", s_reconnect_attempts + 1);
            if (connect_to(s_saved_addr, s_saved_addr_type) != ESP_OK) {
                schedule_reconnect_after_failure();
            }
        }
    }
}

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

// Reconnect timer callback — just wakes the reconnect task
static void reconnect_timer_cb(TimerHandle_t timer)
{
    if (s_reconnect_task_handle) {
        xTaskNotifyGive(s_reconnect_task_handle);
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
            reconnect_policy_reset(&s_reconnect_policy);
            s_reconnect_attempts = 0;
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
            ESP_LOGE(TAG, "Connection failed: %d (attempt %d)", event->connect.status, s_reconnect_attempts + 1);
            if (s_should_reconnect) {
                schedule_reconnect_after_failure();
            } else {
                s_reconnect_attempts++;
                ftms_client_set_state(FTMS_STATE_IDLE);
            }
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGW(TAG, "Disconnected from treadmill (reason=%d)", event->disconnect.reason);
        xTimerStop(s_discovery_timer, 0);
        s_had_working_connection = (ftms_client_get_state() == FTMS_STATE_STREAMING);
        ftms_client_set_state(s_should_reconnect ? FTMS_STATE_RECONNECTING : FTMS_STATE_IDLE);
        ftms_gatt_reset();

        if (s_conn_cb) s_conn_cb(false);

        if (s_should_reconnect) {
            // Fast first reconnect (2s) after a working connection dropped
            s_reconnect_attempts = 0;
            reconnect_policy_reset(&s_reconnect_policy);
            schedule_reconnect(s_had_working_connection ? RECONNECT_FAST_MS : RECONNECT_POLICY_INITIAL_MS);
        }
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
    s_should_reconnect = false;
    reconnect_policy_reset(&s_reconnect_policy);
    s_reconnect_attempts = 0;
    s_had_working_connection = false;

    s_reconnect_timer = xTimerCreate("ftms_recon", pdMS_TO_TICKS(RECONNECT_POLICY_INITIAL_MS),
                                      pdFALSE, NULL, reconnect_timer_cb);
    s_discovery_timer = xTimerCreate("ftms_disc", pdMS_TO_TICKS(DISCOVERY_TIMEOUT_MS),
                                      pdFALSE, NULL, discovery_timeout_cb);

    xTaskCreate(reconnect_task, "ftms_recon", 3072, NULL, 5, &s_reconnect_task_handle);

    ESP_LOGI(TAG, "FTMS client initialized");
    return ESP_OK;
}

uint16_t ftms_client_get_reconnect_attempts(void)
{
    return s_reconnect_attempts;
}

void ftms_client_cancel_reconnect(void)
{
    xTimerStop(s_reconnect_timer, 0);
    s_should_reconnect = false;
}

esp_err_t ftms_client_connect(const uint8_t addr[6], uint8_t addr_type)
{
    portENTER_CRITICAL(&s_session_mux);
    uint32_t connects_before = s_connect_count;
    bool was_new = s_new_session;
    s_new_session = true;
    // A user connect starts a new failure series, not the slow mode of an abandoned one;
    // reset before connecting, so a failure reported meanwhile by NimBLE is not erased
    reconnect_policy_reset(&s_reconnect_policy);
    s_reconnect_attempts = 0;
    portEXIT_CRITICAL(&s_session_mux);

    esp_err_t err = connect_to(addr, addr_type);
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

// Wakes reconnect_task like the timer does: the policy keeps counting failures, so a failed
// manual attempt brings back the rare retries after 10 minutes
esp_err_t ftms_client_reconnect_now(void)
{
    if (ftms_client_get_state() != FTMS_STATE_RECONNECTING) {
        return ESP_ERR_INVALID_STATE;
    }
    xTimerStop(s_reconnect_timer, 0);
    xTaskNotifyGive(s_reconnect_task_handle);
    return ESP_OK;
}

// Reconnects go here directly, so they keep the session of the connection they restore
static esp_err_t connect_to(const uint8_t addr[6], uint8_t addr_type)
{
    ble_gap_disc_cancel();
    ftms_client_set_state(FTMS_STATE_CONNECTING);

    ble_addr_t peer_addr;
    peer_addr.type = addr_type;
    memcpy(peer_addr.val, addr, 6);

    memcpy(s_saved_addr, addr, 6);
    s_saved_addr_type = addr_type;
    s_should_reconnect = true;

    int rc = ble_gap_connect(BLE_OWN_ADDR_PUBLIC, &peer_addr, 3000,
                              NULL, ftms_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Connect failed: %d", rc);
        ftms_client_set_state(FTMS_STATE_IDLE);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Connecting to %02X:%02X:%02X:%02X:%02X:%02X...",
             addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    return ESP_OK;
}

esp_err_t ftms_client_disconnect(void)
{
    s_should_reconnect = false;
    xTimerStop(s_reconnect_timer, 0);
    xTimerStop(s_discovery_timer, 0);

    ftms_state_t state = ftms_client_get_state();
    if (state == FTMS_STATE_CONNECTING) {
        // No conn_handle yet — cancel the pending connect
        ble_gap_conn_cancel();
    } else if (state >= FTMS_STATE_DISCOVERING && state <= FTMS_STATE_STREAMING) {
        int rc = ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        if (rc != 0) {
            ESP_LOGE(TAG, "Disconnect failed: %d", rc);
            return ESP_FAIL;
        }
    }
    ftms_client_set_state(FTMS_STATE_IDLE);
    return ESP_OK;
}
