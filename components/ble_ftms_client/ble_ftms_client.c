#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "ftms_parse.h"
#include "reconnect_policy.h"
#include "event_log.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "ftms_client";

// FTMS UUIDs
static const ble_uuid16_t FTMS_SVC_UUID = BLE_UUID16_INIT(0x1826);
static const ble_uuid16_t TREADMILL_DATA_CHR_UUID = BLE_UUID16_INIT(0x2ACD);
static const ble_uuid16_t FTMS_CONTROL_POINT_UUID = BLE_UUID16_INIT(0x2AD9);

// FTMS Control Point op codes
#define FTMS_CP_REQUEST_CONTROL   0x00
#define FTMS_CP_RESET             0x01
#define FTMS_CP_SET_TARGET_SPEED  0x02
#define FTMS_CP_SET_TARGET_INCLINE 0x03
#define FTMS_CP_START_RESUME      0x07
#define FTMS_CP_STOP_PAUSE        0x08
#define FTMS_CP_RESPONSE          0x80

// State machine
static volatile ftms_state_t s_state = FTMS_STATE_IDLE;

// Callbacks
static ftms_data_cb_t s_data_cb;
static ftms_conn_cb_t s_conn_cb;

// Called after a speed/incline/start/stop Control Point write finishes
static void (*s_cmd_write_cb)(void);

void ftms_client_set_cmd_write_cb(void (*cb)(void))
{
    s_cmd_write_cb = cb;
}

// Connection
static uint16_t s_conn_handle;
static uint16_t s_treadmill_data_val_handle;
static uint16_t s_control_point_val_handle;
static bool s_control_acquired;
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
static int ftms_on_subscribe(uint16_t conn_handle, const struct ble_gatt_error *error,
                             struct ble_gatt_attr *attr, void *arg);
static int ftms_on_chr_discovered(uint16_t conn_handle, const struct ble_gatt_error *error,
                                  const struct ble_gatt_chr *chr, void *arg);
static int ftms_on_svc_discovered(uint16_t conn_handle, const struct ble_gatt_error *error,
                                  const struct ble_gatt_svc *service, void *arg);
static int ftms_on_mtu(uint16_t conn_handle, const struct ble_gatt_error *error,
                       uint16_t mtu, void *arg);
static int ftms_on_cp_subscribe(uint16_t conn_handle, const struct ble_gatt_error *error,
                                struct ble_gatt_attr *attr, void *arg);
static int ftms_on_cp_write(uint16_t conn_handle, const struct ble_gatt_error *error,
                            struct ble_gatt_attr *attr, void *arg);

void ftms_client_set_state(ftms_state_t new_state)
{
    if (s_state != new_state) {
        ESP_LOGI(TAG, "State: %d -> %d", s_state, new_state);
        s_state = new_state;
    }
}

// GATT notification callback
static int ftms_on_notify(uint16_t conn_handle, uint16_t attr_handle,
                          struct os_mbuf *om, void *arg)
{
    uint16_t len = OS_MBUF_PKTLEN(om);
    uint8_t buf[64];
    if (len > sizeof(buf)) len = sizeof(buf);

    int rc = ble_hs_mbuf_to_flat(om, buf, len, NULL);
    if (rc != 0) return 0;

    ftms_treadmill_data_t td;
    if (ftms_parse_treadmill_data(buf, len, &td) && s_data_cb) {
        s_data_cb(&td);
    }
    return 0;
}

// Subscribe to treadmill data notifications
static void subscribe_treadmill_data(uint16_t conn_handle, uint16_t val_handle)
{
    ftms_client_set_state(FTMS_STATE_SUBSCRIBING);
    uint8_t value[2] = {1, 0};
    int rc = ble_gattc_write_flat(conn_handle, val_handle + 1, value, sizeof(value),
                                  ftms_on_subscribe, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Subscribe write failed: %d", rc);
        ftms_client_set_state(FTMS_STATE_DISCOVERING); // stay in discovery state on failure
    }
}

static int ftms_on_subscribe(uint16_t conn_handle, const struct ble_gatt_error *error,
                             struct ble_gatt_attr *attr, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "Subscribed to treadmill data notifications");
        ftms_client_set_state(FTMS_STATE_STREAMING);
        xTimerStop(s_discovery_timer, 0);

        // Also subscribe to Control Point indications if available
        if (s_control_point_val_handle != 0) {
            uint8_t value[2] = {2, 0}; // 0x0002 = indications
            int rc = ble_gattc_write_flat(conn_handle, s_control_point_val_handle + 1,
                                          value, sizeof(value), ftms_on_cp_subscribe, NULL);
            if (rc != 0) {
                ESP_LOGW(TAG, "CP indication subscribe failed: %d", rc);
            }
        }
    } else {
        ESP_LOGE(TAG, "Subscribe failed: %d", error->status);
    }
    return 0;
}

static int ftms_on_cp_subscribe(uint16_t conn_handle, const struct ble_gatt_error *error,
                                struct ble_gatt_attr *attr, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "Subscribed to FTMS Control Point indications");
        // Request control of the treadmill
        uint8_t cmd = FTMS_CP_REQUEST_CONTROL;
        int rc = ble_gattc_write_flat(conn_handle, s_control_point_val_handle,
                                      &cmd, 1, ftms_on_cp_write, NULL);
        if (rc != 0) {
            ESP_LOGW(TAG, "Request control write failed: %d", rc);
        }
    } else {
        ESP_LOGW(TAG, "CP indication subscribe failed: %d", error->status);
    }
    return 0;
}

static int ftms_on_cp_write(uint16_t conn_handle, const struct ble_gatt_error *error,
                            struct ble_gatt_attr *attr, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "FTMS Control Point write OK");
    } else {
        ESP_LOGW(TAG, "FTMS Control Point write failed: %d", error->status);
    }
    return 0;
}

static int ftms_on_cmd_write(uint16_t conn_handle, const struct ble_gatt_error *error,
                             struct ble_gatt_attr *attr, void *arg)
{
    ftms_on_cp_write(conn_handle, error, attr, arg);
    if (s_cmd_write_cb) {
        s_cmd_write_cb();
    }
    return 0;
}

// Characteristic discovery callback
static int ftms_on_chr_discovered(uint16_t conn_handle, const struct ble_gatt_error *error,
                                  const struct ble_gatt_chr *chr, void *arg)
{
    if (error->status == BLE_HS_EDONE) {
        if (s_treadmill_data_val_handle != 0) {
            ESP_LOGI(TAG, "Found Treadmill Data char, handle=%d", s_treadmill_data_val_handle);
            subscribe_treadmill_data(conn_handle, s_treadmill_data_val_handle);
        } else {
            ESP_LOGW(TAG, "Treadmill Data characteristic not found");
        }
        return 0;
    }

    if (error->status != 0) {
        ESP_LOGE(TAG, "Characteristic discovery error: %d", error->status);
        return 0;
    }

    if (ble_uuid_cmp(&chr->uuid.u, &TREADMILL_DATA_CHR_UUID.u) == 0) {
        s_treadmill_data_val_handle = chr->val_handle;
    } else if (ble_uuid_cmp(&chr->uuid.u, &FTMS_CONTROL_POINT_UUID.u) == 0) {
        s_control_point_val_handle = chr->val_handle;
        ESP_LOGI(TAG, "Found FTMS Control Point, handle=%d", s_control_point_val_handle);
    }

    return 0;
}

// Service discovery callback
static int ftms_on_svc_discovered(uint16_t conn_handle, const struct ble_gatt_error *error,
                                  const struct ble_gatt_svc *service, void *arg)
{
    if (error->status == BLE_HS_EDONE) {
        return 0;
    }

    if (error->status != 0) {
        ESP_LOGE(TAG, "Service discovery error: %d", error->status);
        return 0;
    }

    ESP_LOGI(TAG, "FTMS service found, discovering characteristics...");
    int rc = ble_gattc_disc_all_chrs(conn_handle, service->start_handle,
                                      service->end_handle, ftms_on_chr_discovered, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Char discovery start failed: %d", rc);
    }

    return 0;
}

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
        if (s_should_reconnect && s_state == FTMS_STATE_RECONNECTING) {
            ESP_LOGI(TAG, "Attempting reconnection (attempt %d)...", s_reconnect_attempts + 1);
            event_log('I', "Reconnecting to treadmill (attempt %d)...", s_reconnect_attempts + 1);
            if (connect_to(s_saved_addr, s_saved_addr_type) != ESP_OK) {
                schedule_reconnect_after_failure();
            }
        }
    }
}

static void start_service_discovery(uint16_t conn_handle)
{
    int rc = ble_gattc_disc_svc_by_uuid(conn_handle, &FTMS_SVC_UUID.u,
                                        ftms_on_svc_discovered, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Service discovery failed: %d", rc);
    }
}

// At the default MTU of 23 the treadmill cuts Treadmill Data to 16 bytes (no HR, no elapsed
// time), so the MTU is raised before the 2ACD subscription; discovery goes on even if it fails
static int ftms_on_mtu(uint16_t conn_handle, const struct ble_gatt_error *error,
                       uint16_t mtu, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "MTU %d", mtu);
        event_log('I', "MTU %d", mtu);
    } else {
        ESP_LOGW(TAG, "MTU exchange failed: %d", error->status);
        event_log('W', "MTU exchange failed: %d", error->status);
    }
    start_service_discovery(conn_handle);
    return 0;
}

// Discovery timeout — disconnect if stuck in discovery/subscribe
static void discovery_timeout_cb(TimerHandle_t timer)
{
    if (s_state >= FTMS_STATE_DISCOVERING && s_state <= FTMS_STATE_SUBSCRIBING) {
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

            int rc = ble_gattc_exchange_mtu(s_conn_handle, ftms_on_mtu, NULL);
            if (rc != 0) {
                ESP_LOGW(TAG, "MTU exchange not started: %d", rc);
                start_service_discovery(s_conn_handle);
            }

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
        s_had_working_connection = (s_state == FTMS_STATE_STREAMING);
        ftms_client_set_state(s_should_reconnect ? FTMS_STATE_RECONNECTING : FTMS_STATE_IDLE);
        s_treadmill_data_val_handle = 0;
        s_control_point_val_handle = 0;
        s_control_acquired = false;

        if (s_conn_cb) s_conn_cb(false);

        if (s_should_reconnect) {
            // Fast first reconnect (2s) after a working connection dropped
            s_reconnect_attempts = 0;
            reconnect_policy_reset(&s_reconnect_policy);
            schedule_reconnect(s_had_working_connection ? RECONNECT_FAST_MS : RECONNECT_POLICY_INITIAL_MS);
        }
        break;

    case BLE_GAP_EVENT_NOTIFY_RX:
        if (event->notify_rx.attr_handle == s_control_point_val_handle) {
            // Control Point indication response
            uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
            uint8_t resp[8];
            if (len > sizeof(resp)) len = sizeof(resp);
            ble_hs_mbuf_to_flat(event->notify_rx.om, resp, len, NULL);
            if (len >= 3 && resp[0] == FTMS_CP_RESPONSE) {
                uint8_t req_opcode = resp[1];
                uint8_t result = resp[2];
                if (result == 0x01) { // Success
                    ESP_LOGI(TAG, "CP response: op=0x%02X success", req_opcode);
                    if (req_opcode == FTMS_CP_REQUEST_CONTROL) {
                        s_control_acquired = true;
                        ESP_LOGI(TAG, "Treadmill control acquired");
                    }
                } else if (req_opcode == FTMS_CP_SET_TARGET_SPEED) {
                    // Some treadmills answer with an error code and still change speed
                    ESP_LOGI(TAG, "CP response op=0x02 result=0x%02X (telemetry confirms)", result);
                } else {
                    ESP_LOGW(TAG, "CP response: op=0x%02X result=0x%02X", req_opcode, result);
                }
            }
        } else {
            ftms_on_notify(event->notify_rx.conn_handle,
                           event->notify_rx.attr_handle,
                           event->notify_rx.om, NULL);
        }
        break;

    default:
        break;
    }

    return 0;
}

esp_err_t ftms_client_init(ftms_data_cb_t data_cb, ftms_conn_cb_t conn_cb)
{
    s_data_cb = data_cb;
    s_conn_cb = conn_cb;
    s_state = FTMS_STATE_IDLE;
    s_should_reconnect = false;
    s_treadmill_data_val_handle = 0;
    s_control_point_val_handle = 0;
    s_control_acquired = false;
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
    if (s_state != FTMS_STATE_RECONNECTING) {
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

    if (s_state == FTMS_STATE_CONNECTING) {
        // No conn_handle yet — cancel the pending connect
        ble_gap_conn_cancel();
    } else if (s_state >= FTMS_STATE_DISCOVERING && s_state <= FTMS_STATE_STREAMING) {
        int rc = ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        if (rc != 0) {
            ESP_LOGE(TAG, "Disconnect failed: %d", rc);
            return ESP_FAIL;
        }
    }
    ftms_client_set_state(FTMS_STATE_IDLE);
    return ESP_OK;
}

bool ftms_client_is_connected(void)
{
    return s_state >= FTMS_STATE_DISCOVERING && s_state <= FTMS_STATE_STREAMING;
}

ftms_state_t ftms_client_get_state(void)
{
    return s_state;
}

bool ftms_client_has_control(void)
{
    return s_control_acquired;
}

esp_err_t ftms_client_set_target_speed(uint16_t speed_units)
{
    if (!s_control_acquired || s_control_point_val_handle == 0) {
        ESP_LOGW(TAG, "Cannot set speed: no control");
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t cmd[3];
    cmd[0] = FTMS_CP_SET_TARGET_SPEED;
    cmd[1] = speed_units & 0xFF;
    cmd[2] = (speed_units >> 8) & 0xFF;

    int rc = ble_gattc_write_flat(s_conn_handle, s_control_point_val_handle,
                                  cmd, sizeof(cmd), ftms_on_cmd_write, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Set target speed write failed: %d", rc);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Set target speed: %u units", speed_units);
    return ESP_OK;
}

esp_err_t ftms_client_set_target_incline(int16_t incline_01pct)
{
    if (!s_control_acquired || s_control_point_val_handle == 0) {
        ESP_LOGW(TAG, "Cannot set incline: no control");
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t cmd[3];
    cmd[0] = FTMS_CP_SET_TARGET_INCLINE;
    cmd[1] = incline_01pct & 0xFF;
    cmd[2] = (incline_01pct >> 8) & 0xFF;

    int rc = ble_gattc_write_flat(s_conn_handle, s_control_point_val_handle,
                                  cmd, sizeof(cmd), ftms_on_cmd_write, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Set target incline write failed: %d", rc);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Set target incline: %d (0.1%%)", incline_01pct);
    return ESP_OK;
}

esp_err_t ftms_client_start_treadmill(void)
{
    if (!s_control_acquired || s_control_point_val_handle == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t cmd = FTMS_CP_START_RESUME;
    int rc = ble_gattc_write_flat(s_conn_handle, s_control_point_val_handle,
                                  &cmd, 1, ftms_on_cmd_write, NULL);
    return rc == 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t ftms_client_stop_treadmill(void)
{
    if (!s_control_acquired || s_control_point_val_handle == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t cmd[2] = {FTMS_CP_STOP_PAUSE, 0x01}; // 0x01 = Stop
    int rc = ble_gattc_write_flat(s_conn_handle, s_control_point_val_handle,
                                  cmd, sizeof(cmd), ftms_on_cmd_write, NULL);
    return rc == 0 ? ESP_OK : ESP_FAIL;
}
