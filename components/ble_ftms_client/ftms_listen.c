#include "ftms_listen.h"
#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "event_log.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "nimble/nimble_npl.h"
#include "nimble/nimble_port.h"
#include "freertos/FreeRTOS.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "ftms_client";

#define LISTEN_RETRY_MS 2000 // pause after NimBLE refused or ended a listen
#define ADDR_TEXT_SIZE 18    // "XX:XX:XX:XX:XX:XX" and the terminator

// 30 ms of every 300 ms: catches an advertisement within a few
// seconds, leaves the shared radio to Wi-Fi the rest of the time
static const struct ble_gap_conn_params LISTEN_PARAMS = {
    .scan_itvl = BLE_GAP_SCAN_ITVL_MS(300),
    .scan_window = BLE_GAP_SCAN_WIN_MS(30),
    .itvl_min = BLE_GAP_INITIAL_CONN_ITVL_MIN,
    .itvl_max = BLE_GAP_INITIAL_CONN_ITVL_MAX,
    .latency = BLE_GAP_INITIAL_CONN_LATENCY,
    .supervision_timeout = BLE_GAP_INITIAL_SUPERVISION_TIMEOUT,
    .min_ce_len = BLE_GAP_INITIAL_CONN_MIN_CE_LEN,
    .max_ce_len = BLE_GAP_INITIAL_CONN_MAX_CE_LEN,
};

typedef enum {
    REQUEST_NONE = 0,
    REQUEST_LISTEN,
    REQUEST_STOP_RETRIES,
    REQUEST_RETRY_NOW,
} request_kind_t;

typedef struct {
    request_kind_t kind;
    uint8_t addr[6];
    uint8_t addr_type;
} listen_request_t;

// Callers leave a request here and return without waiting for the host: the listen state lives
// only on the NimBLE host task, and auto-connect calls from that task, which cannot wait for
// itself. A newer request replaces one the host has not taken yet.
static listen_request_t s_mailbox;
static portMUX_TYPE s_mailbox_mux = portMUX_INITIALIZER_UNLOCKED;
static struct ble_npl_event s_wake_event;
// True while s_wake_event waits in the host queue, so it is never queued twice
static atomic_bool s_wake_queued;

// Listen state: read and written only by the NimBLE host task
static ble_gap_event_fn *s_gap_cb;
static uint8_t s_saved_addr[6];
static uint8_t s_saved_addr_type;
static bool s_should_reconnect;
static struct ble_npl_callout s_retry_timer;
// Stopping or re-arming the callout does not take back an event its timer already queued, so
// the callback acts only on a retry that is armed and whose timer has run out
static bool s_retry_armed;
static uint16_t s_reconnect_attempts; // also read by HTTP tasks for the panel

static void post_request(const listen_request_t *request);
static void host_step(struct ble_npl_event *ev);
static void start_listening(const listen_request_t *request);
static bool stop_scan(void);
static void listen_now(void);
static void format_saved_addr(char text[ADDR_TEXT_SIZE]);
static void schedule_retry(void);
static void disarm_retry(void);
static void listen_step(struct ble_npl_event *ev);

void ftms_listen_init(ble_gap_event_fn *gap_cb)
{
    s_gap_cb = gap_cb;
    s_should_reconnect = false;
    s_retry_armed = false;
    s_reconnect_attempts = 0;
    s_mailbox.kind = REQUEST_NONE;
    atomic_store(&s_wake_queued, false);

    ble_npl_event_init(&s_wake_event, host_step, NULL);
    ble_npl_callout_init(&s_retry_timer, nimble_port_get_dflt_eventq(), listen_step, NULL);
}

esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type)
{
    listen_request_t request = { .kind = REQUEST_LISTEN, .addr_type = addr_type };
    memcpy(request.addr, addr, 6);
    post_request(&request);
    return ESP_OK;
}

void ftms_listen_on_connected(void)
{
    s_reconnect_attempts = 0;
    disarm_retry();
}

void ftms_listen_on_connect_failed(int status)
{
    ESP_LOGW(TAG, "Listen ended: %d", status);
    event_log('W', "Listen ended (status=%d)", status);
    if (s_should_reconnect) {
        schedule_retry();
    } else {
        ftms_client_set_state(FTMS_STATE_IDLE);
    }
}

void ftms_listen_on_link_lost(void)
{
    ftms_client_set_state(s_should_reconnect ? FTMS_STATE_RECONNECTING : FTMS_STATE_IDLE);
}

void ftms_listen_resume(void)
{
    if (!s_should_reconnect) {
        return;
    }
    // Through the callout, so the GAP call runs after the GAP handler has returned
    s_retry_armed = true;
    ble_npl_callout_reset(&s_retry_timer, 0);
}

uint16_t ftms_client_get_reconnect_attempts(void)
{
    return s_reconnect_attempts;
}

void ftms_client_cancel_reconnect(void)
{
    listen_request_t request = { .kind = REQUEST_STOP_RETRIES };
    post_request(&request);
}

esp_err_t ftms_client_reconnect_now(void)
{
    if (ftms_client_get_state() != FTMS_STATE_RECONNECTING) {
        return ESP_ERR_INVALID_STATE;
    }
    listen_request_t request = { .kind = REQUEST_RETRY_NOW };
    post_request(&request);
    return ESP_OK;
}

esp_err_t ftms_client_disconnect(void)
{
    ftms_client_cancel_reconnect();
    ftms_client_discovery_done();

    if (ftms_client_get_state() == FTMS_STATE_RECONNECTING) {
        int rc = ble_gap_conn_cancel();
        // BLE_HS_EALREADY: the pause before a retry, no listen to cancel
        if (rc != 0 && rc != BLE_HS_EALREADY) {
            ESP_LOGE(TAG, "Listen cancel failed: %d", rc);
            return ESP_FAIL;
        }
    } else if (ftms_client_is_connected()) {
        if (ftms_client_terminate_link() != ESP_OK) {
            return ESP_FAIL;
        }
    }
    ftms_client_set_state(FTMS_STATE_IDLE);
    return ESP_OK;
}

static void post_request(const listen_request_t *request)
{
    portENTER_CRITICAL(&s_mailbox_mux);
    s_mailbox = *request;
    portEXIT_CRITICAL(&s_mailbox_mux);

    bool already_queued = false;
    if (atomic_compare_exchange_strong(&s_wake_queued, &already_queued, true)) {
        ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_wake_event);
    }
}

static void host_step(struct ble_npl_event *ev)
{
    // Cleared before the mailbox is read: a request posted from here on queues a new wake
    atomic_store(&s_wake_queued, false);

    portENTER_CRITICAL(&s_mailbox_mux);
    listen_request_t request = s_mailbox;
    s_mailbox.kind = REQUEST_NONE;
    portEXIT_CRITICAL(&s_mailbox_mux);

    switch (request.kind) {
    case REQUEST_LISTEN:
        start_listening(&request);
        break;
    case REQUEST_STOP_RETRIES:
        s_should_reconnect = false;
        disarm_retry();
        break;
    case REQUEST_RETRY_NOW:
        if (s_retry_armed) {
            ble_npl_callout_reset(&s_retry_timer, 0);
        }
        break;
    case REQUEST_NONE:
        break;
    }
}

// The session mark and the saved address change only here, once no link, listen for the
// previous treadmill or scan is left that could still report under them
static void start_listening(const listen_request_t *request)
{
    if (ftms_client_is_connected()) {
        ESP_LOGW(TAG, "Connect refused: treadmill connected");
        event_log('W', "Connect refused: treadmill connected");
        return;
    }
    if (ble_gap_conn_active()) {
        ESP_LOGW(TAG, "Connect refused: listen pending");
        event_log('W', "Connect refused: listen pending");
        return;
    }
    if (ftms_client_get_state() == FTMS_STATE_SCANNING && !stop_scan()) {
        return;
    }

    ftms_client_begin_session();
    memcpy(s_saved_addr, request->addr, 6);
    s_saved_addr_type = request->addr_type;
    s_should_reconnect = true;
    s_reconnect_attempts = 0;
    ftms_client_set_state(FTMS_STATE_RECONNECTING);
    listen_now();
}

static bool stop_scan(void)
{
    int rc = ble_gap_disc_cancel();
    // BLE_HS_EALREADY: the scan ended by itself meanwhile
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "Scan stop failed: %d", rc);
        event_log('E', "Scan stop failed (rc=%d)", rc);
        return false;
    }
    return true;
}

static void listen_now(void)
{
    if (ble_gap_conn_active()) {
        return;
    }

    ble_addr_t peer_addr;
    peer_addr.type = s_saved_addr_type;
    memcpy(peer_addr.val, s_saved_addr, 6);
    char addr_text[ADDR_TEXT_SIZE];
    format_saved_addr(addr_text);

    int rc = ble_gap_connect(BLE_OWN_ADDR_PUBLIC, &peer_addr, BLE_HS_FOREVER,
                             &LISTEN_PARAMS, s_gap_cb, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "Listen refused for %s: %d", addr_text, rc);
        event_log('W', "Listen refused for %s (rc=%d)", addr_text, rc);
        schedule_retry();
        return;
    }

    ESP_LOGI(TAG, "Listening for %s", addr_text);
    event_log('I', "Listening for %s", addr_text);
}

static void format_saved_addr(char text[ADDR_TEXT_SIZE])
{
    snprintf(text, ADDR_TEXT_SIZE, "%02X:%02X:%02X:%02X:%02X:%02X",
             s_saved_addr[5], s_saved_addr[4], s_saved_addr[3],
             s_saved_addr[2], s_saved_addr[1], s_saved_addr[0]);
}

// The only place that plans the next listen attempt after a failure
static void schedule_retry(void)
{
    s_retry_armed = true;
    ble_npl_callout_reset(&s_retry_timer, ble_npl_time_ms_to_ticks32(LISTEN_RETRY_MS));
    s_reconnect_attempts++;
}

static void disarm_retry(void)
{
    s_retry_armed = false;
    ble_npl_callout_stop(&s_retry_timer);
}

static void listen_step(struct ble_npl_event *ev)
{
    if (!s_retry_armed || ble_npl_callout_is_active(&s_retry_timer)) {
        return;
    }
    s_retry_armed = false;
    if (s_should_reconnect && ftms_client_get_state() == FTMS_STATE_RECONNECTING) {
        listen_now();
    }
}
