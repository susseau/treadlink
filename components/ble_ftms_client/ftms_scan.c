#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include <string.h>

#define FTMS_SVC_UUID16 0x1826
#define SCAN_DURATION_MS 10000

static const char *TAG = "ftms_client";

static ftms_scan_result_t s_scan_results[FTMS_MAX_SCAN_RESULTS];
static uint8_t s_scan_count;
static ftms_scan_cb_t s_scan_cb;

static int scan_gap_event(struct ble_gap_event *event, void *arg);
static int start_discovery(void);

void ftms_client_set_scan_cb(ftms_scan_cb_t cb)
{
    s_scan_cb = cb;
}

// A scan here would move the state off a live link or pending connect without closing it
static bool treadmill_connected(ftms_state_t state)
{
    return state >= FTMS_STATE_CONNECTING && state <= FTMS_STATE_STREAMING;
}

esp_err_t ftms_client_scan_start(void)
{
    ftms_state_t state = ftms_client_get_state();
    if (treadmill_connected(state)) {
        ESP_LOGW(TAG, "Scan refused: treadmill connected");
        return ESP_ERR_INVALID_STATE;
    }

    // Stop any active reconnect before scanning
    if (state == FTMS_STATE_RECONNECTING) {
        ftms_client_cancel_reconnect();
    }

    s_scan_count = 0;
    ftms_client_set_state(FTMS_STATE_SCANNING);
    if (start_discovery() != 0) {
        ftms_client_set_state(FTMS_STATE_IDLE);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Scanning for FTMS devices (%ds)...", SCAN_DURATION_MS / 1000);
    return ESP_OK;
}

static int start_discovery(void)
{
    struct ble_gap_disc_params disc_params = {
        .itvl = 0,
        .window = 0,
        .filter_policy = BLE_HCI_CONN_FILT_NO_WL,
        .limited = 0,
        .passive = 0,
        .filter_duplicates = 0,
    };

    int rc = ble_gap_disc(BLE_OWN_ADDR_PUBLIC, SCAN_DURATION_MS, &disc_params,
                           scan_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Scan start failed: %d", rc);
    }
    return rc;
}

esp_err_t ftms_client_scan_stop(void)
{
    ble_gap_disc_cancel();
    if (ftms_client_get_state() == FTMS_STATE_SCANNING) {
        ftms_client_set_state(FTMS_STATE_IDLE);
    }
    return ESP_OK;
}

const ftms_scan_result_t *ftms_client_get_scan_results(uint8_t *count)
{
    *count = s_scan_count;
    return s_scan_results;
}

void ftms_client_clear_scan_results(void)
{
    s_scan_count = 0;
}

static bool advertises_ftms(const struct ble_hs_adv_fields *fields)
{
    for (int i = 0; i < fields->num_uuids16; i++) {
        if (ble_uuid_u16(&fields->uuids16[i].u) == FTMS_SVC_UUID16) {
            return true;
        }
    }
    return false;
}

static void copy_name(char *dst, size_t dst_size, const struct ble_hs_adv_fields *fields)
{
    size_t copy_len = fields->name_len < dst_size - 1 ? fields->name_len : dst_size - 1;
    memcpy(dst, fields->name, copy_len);
    dst[copy_len] = '\0';
}

static bool has_name(const struct ble_hs_adv_fields *fields)
{
    return fields->name != NULL && fields->name_len > 0;
}

static ftms_scan_result_t *find_result(const uint8_t addr[6])
{
    for (int i = 0; i < s_scan_count; i++) {
        if (memcmp(s_scan_results[i].addr, addr, 6) == 0) {
            return &s_scan_results[i];
        }
    }
    return NULL;
}

// A later advertisement may carry the name missing from the first one
static void update_result(ftms_scan_result_t *r, const struct ble_gap_disc_desc *disc,
                          const struct ble_hs_adv_fields *fields)
{
    if (has_name(fields) && r->name[0] == '\0') {
        copy_name(r->name, sizeof(r->name), fields);
    }
    if (disc->rssi > r->rssi) {
        r->rssi = disc->rssi;
    }
}

static void add_result(const struct ble_gap_disc_desc *disc, const struct ble_hs_adv_fields *fields)
{
    if (s_scan_count >= FTMS_MAX_SCAN_RESULTS) {
        return;
    }

    ftms_scan_result_t *r = &s_scan_results[s_scan_count];
    memcpy(r->addr, disc->addr.val, 6);
    r->addr_type = disc->addr.type;
    r->rssi = disc->rssi;
    if (has_name(fields)) {
        copy_name(r->name, sizeof(r->name), fields);
    } else {
        r->name[0] = '\0';
    }

    ESP_LOGI(TAG, "Found FTMS device: %s (RSSI: %d)", r->name, r->rssi);
    s_scan_count++;

    if (s_scan_cb) {
        s_scan_cb(r);
    }
}

static void on_discovered(const struct ble_gap_disc_desc *disc)
{
    struct ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields, disc->data, disc->length_data) != 0) {
        return;
    }
    if (!advertises_ftms(&fields)) {
        return;
    }

    ftms_scan_result_t *known = find_result(disc->addr.val);
    if (known) {
        update_result(known, disc, &fields);
    } else {
        add_result(disc, &fields);
    }
}

static int scan_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_DISC:
        on_discovered(&event->disc);
        break;

    case BLE_GAP_EVENT_DISC_COMPLETE:
        ESP_LOGI(TAG, "Scan complete, found %d devices", s_scan_count);
        if (ftms_client_get_state() == FTMS_STATE_SCANNING) {
            ftms_client_set_state(FTMS_STATE_IDLE);
        }
        break;

    default:
        break;
    }
    return 0;
}
