#include "ftms_gatt.h"
#include "ftms_client_internal.h"
#include "ftms_parse.h"
#include "event_log.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gatt.h"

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

static ftms_data_cb_t s_data_cb;
// Called after a speed/incline/start/stop Control Point write finishes
static void (*s_cmd_write_cb)(void);

void ftms_client_set_cmd_write_cb(void (*cb)(void))
{
    s_cmd_write_cb = cb;
}

static uint16_t s_conn_handle;
static uint16_t s_treadmill_data_val_handle;
static uint16_t s_control_point_val_handle;
static bool s_control_acquired;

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
        ftms_client_discovery_done();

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

void ftms_gatt_init(ftms_data_cb_t data_cb)
{
    s_data_cb = data_cb;
    ftms_gatt_reset();
}

void ftms_gatt_start(uint16_t conn_handle)
{
    s_conn_handle = conn_handle;
    int rc = ble_gattc_exchange_mtu(conn_handle, ftms_on_mtu, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "MTU exchange not started: %d", rc);
        start_service_discovery(conn_handle);
    }
}

void ftms_gatt_reset(void)
{
    s_treadmill_data_val_handle = 0;
    s_control_point_val_handle = 0;
    s_control_acquired = false;
}

void ftms_gatt_on_notify_rx(const struct ble_gap_event *event)
{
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
