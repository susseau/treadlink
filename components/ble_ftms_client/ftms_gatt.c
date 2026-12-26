#include "ftms_gatt.h"
#include "ftms_client_internal.h"
#include "ftms_parse.h"
#include "event_log.h"
#include "esp_log.h"
#include <stdarg.h>
#include <stdio.h>
#include "host/ble_hs.h"
#include "host/ble_gatt.h"

static const char *TAG = "ftms_client";

// FTMS UUIDs
static const ble_uuid16_t FTMS_SVC_UUID = BLE_UUID16_INIT(0x1826);
static const ble_uuid16_t TREADMILL_DATA_CHR_UUID = BLE_UUID16_INIT(0x2ACD);
static const ble_uuid16_t FTMS_CONTROL_POINT_UUID = BLE_UUID16_INIT(0x2AD9);
static const ble_uuid16_t SPEED_RANGE_CHR_UUID = BLE_UUID16_INIT(0x2AD4);

static ftms_data_cb_t s_data_cb;
static ftms_gatt_cp_events_t s_cp_events;

static uint16_t s_conn_handle;
static uint16_t s_treadmill_data_val_handle;
static uint16_t s_control_point_val_handle;
static uint16_t s_speed_range_val_handle;
static uint16_t s_service_end_handle;
static ftms_handle_range_t s_treadmill_data_dsc_range;
static ftms_handle_range_t s_control_point_dsc_range;
static uint16_t s_treadmill_data_cccd_handle;
static uint16_t s_control_point_cccd_handle;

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
static int ftms_on_speed_range_read(uint16_t conn_handle, const struct ble_gatt_error *error,
                                    struct ble_gatt_attr *attr, void *arg);
static int ftms_on_treadmill_data_dsc(uint16_t conn_handle, const struct ble_gatt_error *error,
                                      uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc,
                                      void *arg);
static int ftms_on_control_point_dsc(uint16_t conn_handle, const struct ble_gatt_error *error,
                                     uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc,
                                     void *arg);

void ftms_gatt_set_cp_events(const ftms_gatt_cp_events_t *events)
{
    s_cp_events = *events;
}

// GATT notification callback
static void ftms_on_notify(struct os_mbuf *om)
{
    uint16_t len = OS_MBUF_PKTLEN(om);
    uint8_t buf[64];
    if (len > sizeof(buf)) len = sizeof(buf);

    int rc = ble_hs_mbuf_to_flat(om, buf, len, NULL);
    if (rc != 0) return;

    ftms_treadmill_data_t td;
    if (!ftms_parse_treadmill_data(buf, len, &td)) return;
    // Consumers would take the missing speed for a stopped belt
    if (!td.has_speed) return;
    if (s_data_cb) s_data_cb(&td);
}

// Subscribe to treadmill data notifications
static void subscribe_treadmill_data(uint16_t conn_handle)
{
    ftms_client_set_state(FTMS_STATE_SUBSCRIBING);
    uint8_t value[2] = {1, 0};
    int rc = ble_gattc_write_flat(conn_handle, s_treadmill_data_cccd_handle, value, sizeof(value),
                                  ftms_on_subscribe, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Subscribe write failed: %d", rc);
        ftms_client_set_state(FTMS_STATE_DISCOVERING); // stay in discovery state on failure
    }
}

static void subscribe_control_point(uint16_t conn_handle)
{
    if (s_control_point_cccd_handle == 0) {
        s_cp_events.on_missing();
        return;
    }
    uint8_t value[2] = {2, 0}; // 0x0002 = indications
    int rc = ble_gattc_write_flat(conn_handle, s_control_point_cccd_handle,
                                  value, sizeof(value), ftms_on_cp_subscribe, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "CP indication subscribe failed: %d", rc);
        s_cp_events.on_missing();
    }
}

static int ftms_on_subscribe(uint16_t conn_handle, const struct ble_gatt_error *error,
                             struct ble_gatt_attr *attr, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "Subscribed to treadmill data notifications");
        ftms_client_set_state(FTMS_STATE_STREAMING);
        ftms_client_discovery_done();
        subscribe_control_point(conn_handle);
    } else {
        ESP_LOGE(TAG, "Subscribe failed: %d", error->status);
    }
    return 0;
}

static void read_speed_range(uint16_t conn_handle)
{
    if (s_speed_range_val_handle == 0) {
        s_cp_events.on_ready();
        return;
    }
    int rc = ble_gattc_read(conn_handle, s_speed_range_val_handle,
                            ftms_on_speed_range_read, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "Speed range read not started: %d", rc);
        s_cp_events.on_ready();
    }
}

static int ftms_on_cp_subscribe(uint16_t conn_handle, const struct ble_gatt_error *error,
                                struct ble_gatt_attr *attr, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "Subscribed to FTMS Control Point indications");
        read_speed_range(conn_handle);
    } else {
        ESP_LOGW(TAG, "CP indication subscribe failed: %d", error->status);
        s_cp_events.on_missing();
    }
    return 0;
}

// The Control Point works without the range, so every read failure ends in on_ready
static int ftms_on_speed_range_read(uint16_t conn_handle, const struct ble_gatt_error *error,
                                    struct ble_gatt_attr *attr, void *arg)
{
    if (error->status != 0) {
        ESP_LOGW(TAG, "Speed range read failed: %d", error->status);
        s_cp_events.on_ready();
        return 0;
    }
    uint16_t len = OS_MBUF_PKTLEN(attr->om);
    uint8_t range[6];
    if (len > sizeof(range)) len = sizeof(range);
    if (ble_hs_mbuf_to_flat(attr->om, range, len, NULL) != 0) {
        ESP_LOGW(TAG, "Speed range read returned no data");
        s_cp_events.on_ready();
        return 0;
    }
    s_cp_events.on_speed_range(range, len);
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
    s_cp_events.on_write_done(error->status == 0);
    return 0;
}

bool ftms_gatt_cp_write(const uint8_t *bytes, size_t len)
{
    if (s_control_point_val_handle == 0) {
        return false;
    }
    int rc = ble_gattc_write_flat(s_conn_handle, s_control_point_val_handle,
                                  bytes, len, ftms_on_cp_write, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "FTMS Control Point write not started: %d", rc);
    }
    return rc == 0;
}

// Descriptor discovery: NimBLE reports the range start as chr_val_handle, not the
// descriptor owner, so each call covers one characteristic and cb_arg names the target

static bool dsc_range_is_empty(const ftms_handle_range_t *range)
{
    return range->end == range->start;
}

static int discover_cccd(uint16_t conn_handle, const ftms_handle_range_t *range,
                         ble_gatt_dsc_fn *cb, uint16_t *cccd_handle)
{
    return ble_gattc_disc_all_dscs(conn_handle, range->start, range->end, cb, cccd_handle);
}

static void remember_cccd(const struct ble_gatt_dsc *dsc, uint16_t *cccd_handle)
{
    if (*cccd_handle == 0 && ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16) {
        *cccd_handle = dsc->handle;
    }
}

static void log_dsc_failure(char level, const char *fmt, va_list args)
{
    char text[64];
    vsnprintf(text, sizeof(text), fmt, args);
    if (level == 'E') {
        ESP_LOGE(TAG, "%s", text);
    } else {
        ESP_LOGW(TAG, "%s", text);
    }
    event_log(level, "%s", text);
}

__attribute__((format(printf, 1, 2)))
static void treadmill_data_dsc_failed(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    log_dsc_failure('E', fmt, args);
    va_end(args);
    ftms_client_set_state(FTMS_STATE_DISCOVERING);
}

// A Control Point failure leaves treadmill data working: 2ACD is still subscribed and the
// missing CP CCCD reports on_missing after that subscription
__attribute__((format(printf, 1, 2)))
static void control_point_dsc_failed(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    log_dsc_failure('W', fmt, args);
    va_end(args);
    s_control_point_cccd_handle = 0;
}

static void discover_treadmill_data_cccd(uint16_t conn_handle)
{
    if (dsc_range_is_empty(&s_treadmill_data_dsc_range)) {
        treadmill_data_dsc_failed("Treadmill Data CCCD not found");
        return;
    }
    int rc = discover_cccd(conn_handle, &s_treadmill_data_dsc_range,
                           ftms_on_treadmill_data_dsc, &s_treadmill_data_cccd_handle);
    if (rc != 0) {
        treadmill_data_dsc_failed("Treadmill Data descriptor discovery not started: %d", rc);
    }
}

static void discover_control_point_cccd(uint16_t conn_handle)
{
    if (s_control_point_val_handle == 0) {
        subscribe_treadmill_data(conn_handle);
        return;
    }
    if (dsc_range_is_empty(&s_control_point_dsc_range)) {
        control_point_dsc_failed("Control Point CCCD not found");
        subscribe_treadmill_data(conn_handle);
        return;
    }
    int rc = discover_cccd(conn_handle, &s_control_point_dsc_range,
                           ftms_on_control_point_dsc, &s_control_point_cccd_handle);
    if (rc != 0) {
        control_point_dsc_failed("Control Point descriptor discovery not started: %d", rc);
        subscribe_treadmill_data(conn_handle);
    }
}

static int ftms_on_treadmill_data_dsc(uint16_t conn_handle, const struct ble_gatt_error *error,
                                      uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc,
                                      void *arg)
{
    if (error->status == 0) {
        remember_cccd(dsc, arg);
        return 0;
    }
    if (error->status != BLE_HS_EDONE) {
        treadmill_data_dsc_failed("Treadmill Data descriptor discovery error: %d", error->status);
        return 0;
    }
    if (s_treadmill_data_cccd_handle == 0) {
        treadmill_data_dsc_failed("Treadmill Data CCCD not found");
        return 0;
    }
    discover_control_point_cccd(conn_handle);
    return 0;
}

static int ftms_on_control_point_dsc(uint16_t conn_handle, const struct ble_gatt_error *error,
                                     uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc,
                                     void *arg)
{
    if (error->status == 0) {
        remember_cccd(dsc, arg);
        return 0;
    }
    if (error->status != BLE_HS_EDONE) {
        control_point_dsc_failed("Control Point descriptor discovery error: %d", error->status);
    } else if (s_control_point_cccd_handle == 0) {
        control_point_dsc_failed("Control Point CCCD not found");
    }
    subscribe_treadmill_data(conn_handle);
    return 0;
}

static void characteristics_done(uint16_t conn_handle)
{
    if (s_treadmill_data_val_handle == 0) {
        ESP_LOGW(TAG, "Treadmill Data characteristic not found");
        return;
    }
    ESP_LOGI(TAG, "Found Treadmill Data char, handle=%d", s_treadmill_data_val_handle);
    ftms_dsc_range_finish(&s_treadmill_data_dsc_range, s_service_end_handle);
    ftms_dsc_range_finish(&s_control_point_dsc_range, s_service_end_handle);
    discover_treadmill_data_cccd(conn_handle);
}

static void track_characteristic(const struct ble_gatt_chr *chr)
{
    ftms_dsc_range_on_decl(&s_treadmill_data_dsc_range, chr->def_handle);
    ftms_dsc_range_on_decl(&s_control_point_dsc_range, chr->def_handle);
    if (ble_uuid_cmp(&chr->uuid.u, &TREADMILL_DATA_CHR_UUID.u) == 0) {
        s_treadmill_data_val_handle = chr->val_handle;
        s_treadmill_data_dsc_range = (ftms_handle_range_t){chr->val_handle, 0};
    } else if (ble_uuid_cmp(&chr->uuid.u, &FTMS_CONTROL_POINT_UUID.u) == 0) {
        s_control_point_val_handle = chr->val_handle;
        s_control_point_dsc_range = (ftms_handle_range_t){chr->val_handle, 0};
        ESP_LOGI(TAG, "Found FTMS Control Point, handle=%d", s_control_point_val_handle);
    } else if (ble_uuid_cmp(&chr->uuid.u, &SPEED_RANGE_CHR_UUID.u) == 0) {
        s_speed_range_val_handle = chr->val_handle;
    }
}

// Characteristic discovery callback
static int ftms_on_chr_discovered(uint16_t conn_handle, const struct ble_gatt_error *error,
                                  const struct ble_gatt_chr *chr, void *arg)
{
    if (error->status == BLE_HS_EDONE) {
        characteristics_done(conn_handle);
        return 0;
    }
    if (error->status != 0) {
        ESP_LOGE(TAG, "Characteristic discovery error: %d", error->status);
        return 0;
    }
    track_characteristic(chr);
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
    s_service_end_handle = service->end_handle;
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
    s_speed_range_val_handle = 0;
    s_service_end_handle = 0;
    s_treadmill_data_dsc_range = (ftms_handle_range_t){0, 0};
    s_control_point_dsc_range = (ftms_handle_range_t){0, 0};
    s_treadmill_data_cccd_handle = 0;
    s_control_point_cccd_handle = 0;
}

static void on_control_point_indication(const struct ble_gap_event *event)
{
    uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
    uint8_t resp[8];
    if (len > sizeof(resp)) len = sizeof(resp);
    if (ble_hs_mbuf_to_flat(event->notify_rx.om, resp, len, NULL) != 0) return;
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, resp, len, ESP_LOG_DEBUG);
    s_cp_events.on_indication(resp, len);
}

void ftms_gatt_on_notify_rx(const struct ble_gap_event *event)
{
    switch (ftms_notify_route(event->notify_rx.attr_handle,
                              s_treadmill_data_val_handle,
                              s_control_point_val_handle)) {
    case FTMS_NOTIFY_TREADMILL_DATA:
        ftms_on_notify(event->notify_rx.om);
        break;
    case FTMS_NOTIFY_CONTROL_POINT:
        on_control_point_indication(event);
        break;
    case FTMS_NOTIFY_UNKNOWN:
        ESP_LOGD(TAG, "Notification from unknown handle %d",
                 event->notify_rx.attr_handle);
        break;
    }
}
