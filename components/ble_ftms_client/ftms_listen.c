#include "ftms_listen.h"
#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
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

#define RECONNECT_FAST_MS 2000 // first attempt after real disconnect

static ble_gap_event_fn *s_gap_cb;
static TimerHandle_t s_reconnect_timer;
// Reconnect task — runs BLE GAP calls on its own stack (not timer service task)
static TaskHandle_t s_reconnect_task_handle;
static uint8_t s_saved_addr[6];
static uint8_t s_saved_addr_type;
static bool s_should_reconnect;
static reconnect_policy_t s_reconnect_policy;
static uint16_t s_reconnect_attempts;
static bool s_had_working_connection; // true if we were streaming before disconnect

static void reconnect_task(void *arg);
static void reconnect_timer_cb(TimerHandle_t timer);
static void listen_step(void);
static void schedule_reconnect(uint32_t delay_ms);
static void schedule_reconnect_after_failure(void);

void ftms_listen_init(ble_gap_event_fn *gap_cb)
{
    s_gap_cb = gap_cb;
    s_should_reconnect = false;
    reconnect_policy_reset(&s_reconnect_policy);
    s_reconnect_attempts = 0;
    s_had_working_connection = false;

    s_reconnect_timer = xTimerCreate("ftms_recon", pdMS_TO_TICKS(RECONNECT_POLICY_INITIAL_MS),
                                      pdFALSE, NULL, reconnect_timer_cb);
    xTaskCreate(reconnect_task, "ftms_recon", 3072, NULL, 5, &s_reconnect_task_handle);
}

// Reconnects go here directly, so they keep the session of the connection they restore
esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type)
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
                              NULL, s_gap_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Connect failed: %d", rc);
        ftms_client_set_state(FTMS_STATE_IDLE);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Connecting to %02X:%02X:%02X:%02X:%02X:%02X...",
             addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    return ESP_OK;
}

void ftms_listen_reset_series(void)
{
    reconnect_policy_reset(&s_reconnect_policy);
    s_reconnect_attempts = 0;
}

void ftms_listen_on_connected(void)
{
    ftms_listen_reset_series();
}

void ftms_listen_on_connect_failed(int status)
{
    ESP_LOGE(TAG, "Connection failed: %d (attempt %d)", status, s_reconnect_attempts + 1);
    if (s_should_reconnect) {
        schedule_reconnect_after_failure();
    } else {
        s_reconnect_attempts++;
        ftms_client_set_state(FTMS_STATE_IDLE);
    }
}

void ftms_listen_on_link_lost(void)
{
    s_had_working_connection = (ftms_client_get_state() == FTMS_STATE_STREAMING);
    ftms_client_set_state(s_should_reconnect ? FTMS_STATE_RECONNECTING : FTMS_STATE_IDLE);
}

void ftms_listen_resume(void)
{
    if (!s_should_reconnect) {
        return;
    }
    // Fast first reconnect (2s) after a working connection dropped
    s_reconnect_attempts = 0;
    reconnect_policy_reset(&s_reconnect_policy);
    schedule_reconnect(s_had_working_connection ? RECONNECT_FAST_MS : RECONNECT_POLICY_INITIAL_MS);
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

esp_err_t ftms_client_disconnect(void)
{
    ftms_client_cancel_reconnect();
    ftms_client_discovery_done();

    ftms_state_t state = ftms_client_get_state();
    if (state == FTMS_STATE_CONNECTING) {
        // No conn_handle yet — cancel the pending connect
        ble_gap_conn_cancel();
    } else if (state >= FTMS_STATE_DISCOVERING && state <= FTMS_STATE_STREAMING) {
        if (ftms_client_terminate_link() != ESP_OK) {
            return ESP_FAIL;
        }
    }
    ftms_client_set_state(FTMS_STATE_IDLE);
    return ESP_OK;
}

static void reconnect_task(void *arg)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        listen_step();
    }
}

// Reconnect timer callback — just wakes the reconnect task
static void reconnect_timer_cb(TimerHandle_t timer)
{
    if (s_reconnect_task_handle) {
        xTaskNotifyGive(s_reconnect_task_handle);
    }
}

static void listen_step(void)
{
    if (s_should_reconnect && ftms_client_get_state() == FTMS_STATE_RECONNECTING) {
        ESP_LOGI(TAG, "Attempting reconnection (attempt %d)...", s_reconnect_attempts + 1);
        event_log('I', "Reconnecting to treadmill (attempt %d)...", s_reconnect_attempts + 1);
        if (ftms_listen_start(s_saved_addr, s_saved_addr_type) != ESP_OK) {
            schedule_reconnect_after_failure();
        }
    }
}

static void schedule_reconnect_after_failure(void)
{
    s_reconnect_attempts++;
    schedule_reconnect(reconnect_policy_after_failure(&s_reconnect_policy, event_log_now_ms()));
}

// The only place that plans the next reconnect attempt
static void schedule_reconnect(uint32_t delay_ms)
{
    ftms_client_set_state(FTMS_STATE_RECONNECTING);
    xTimerChangePeriod(s_reconnect_timer, pdMS_TO_TICKS(delay_ms), 0);
    xTimerStart(s_reconnect_timer, 0);
    ESP_LOGI(TAG, "Reconnect in %lums (attempt %d)", (unsigned long)delay_ms, s_reconnect_attempts + 1);
}
