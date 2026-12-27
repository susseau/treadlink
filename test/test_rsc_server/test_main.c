// RSC server: watch subscription across connections; setUp resets the server and the fakes,
// nothing else to clean up.
// Run: pio test -e native -f test_rsc_server
#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory; its callbacks leave
// parameters unused as ESP-IDF builds allow
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "../../components/ble_rsc_server/ble_rsc_server.c"

#define MEASUREMENT_UUID 0x2A53
#define MEASUREMENT_HANDLE 12
#define CONN_HANDLE 1

static struct os_mbuf s_mbuf;
static int s_notify_calls;
static uint16_t s_notified_conn;
static ble_gap_event_fn *s_gap_callback;

uint16_t ble_uuid_u16(const ble_uuid_t *uuid) { return 0; }
int os_mbuf_append(struct os_mbuf *om, const void *data, uint16_t len) { return 0; }
struct os_mbuf *ble_hs_mbuf_from_flat(const void *buf, uint16_t len) { return &s_mbuf; }
int ble_gap_conn_find(uint16_t handle, struct ble_gap_conn_desc *out_desc) { return 0; }
int ble_gap_adv_set_fields(const struct ble_hs_adv_fields *fields) { return 0; }
int ble_gap_adv_rsp_set_fields(const struct ble_hs_adv_fields *fields) { return 0; }
int ble_gap_adv_start(uint8_t own_addr_type, const ble_addr_t *direct_addr, int32_t duration_ms,
                      const struct ble_gap_adv_params *params, ble_gap_event_fn *cb, void *cb_arg)
{
    s_gap_callback = cb;
    return 0;
}
int ble_gatts_count_cfg(const struct ble_gatt_svc_def *defs) { return 0; }

// Assigns the handle as NimBLE does when it registers the characteristic
int ble_gatts_add_svcs(const struct ble_gatt_svc_def *svcs)
{
    for (const struct ble_gatt_svc_def *svc = svcs; svc->uuid != NULL; svc++) {
        for (const struct ble_gatt_chr_def *chr = svc->characteristics; chr->uuid != NULL; chr++) {
            if (((const ble_uuid16_t *)chr->uuid)->value == MEASUREMENT_UUID) *chr->val_handle = MEASUREMENT_HANDLE;
        }
    }
    return 0;
}

int ble_store_util_delete_peer(const ble_addr_t *peer_id_addr) { return 0; }
int ble_sm_inject_io(uint16_t conn_handle, struct ble_sm_io *pkey) { return 0; }
const char *ble_svc_gap_device_name(void) { return "TreadLink"; }
uint16_t ble_svc_gap_device_appearance(void) { return 0; }
void event_log(char level, const char *fmt, ...) {}

int ble_gatts_notify_custom(uint16_t conn_handle, uint16_t att_handle, struct os_mbuf *om)
{
    TEST_ASSERT_EQUAL_UINT16(MEASUREMENT_HANDLE, att_handle);
    TEST_ASSERT_EQUAL_PTR(&s_mbuf, om);
    s_notify_calls++;
    s_notified_conn = conn_handle;
    return 0;
}
#pragma GCC diagnostic pop

static void watch_connects(uint16_t conn_handle)
{
    struct ble_gap_event event = {.type = BLE_GAP_EVENT_CONNECT};
    event.connect.conn_handle = conn_handle;
    s_gap_callback(&event, NULL);
}

static void watch_subscribes(void)
{
    struct ble_gap_event event = {.type = BLE_GAP_EVENT_SUBSCRIBE};
    event.subscribe.attr_handle = MEASUREMENT_HANDLE;
    event.subscribe.cur_notify = 1;
    s_gap_callback(&event, NULL);
}

static void watch_disconnects(void)
{
    struct ble_gap_event event = {.type = BLE_GAP_EVENT_DISCONNECT};
    event.disconnect.reason = 0x08;
    s_gap_callback(&event, NULL);
}

static void send_measurement(void)
{
    const rsc_data_t data = {.speed_256ths_mps = 512, .cadence_spm = 160};
    TEST_ASSERT_EQUAL(ESP_OK, rsc_server_notify(&data));
}

void setUp(void)
{
    s_notify_calls = 0;
    s_notified_conn = 0;
    s_gap_callback = NULL;
    TEST_ASSERT_EQUAL(ESP_OK, rsc_server_init(NULL));
    rsc_server_on_central_state(false);
    TEST_ASSERT_NOT_NULL(s_gap_callback);
}

void tearDown(void) {}

static void test_first_connection_subscribed_after_connect_gets_data(void)
{
    watch_connects(CONN_HANDLE);
    watch_subscribes();
    send_measurement();
    TEST_ASSERT_EQUAL_INT(1, s_notify_calls);
    TEST_ASSERT_EQUAL_UINT16(CONN_HANDLE, s_notified_conn);
}

// NimBLE restores the subscription of a bonded watch before it reports the connection
static void test_reconnection_subscribed_before_connect_gets_data(void)
{
    watch_connects(CONN_HANDLE);
    watch_subscribes();
    watch_disconnects();

    watch_subscribes();
    watch_connects(CONN_HANDLE + 1);
    send_measurement();
    TEST_ASSERT_EQUAL_INT(1, s_notify_calls);
    TEST_ASSERT_EQUAL_UINT16(CONN_HANDLE + 1, s_notified_conn);
}

static void test_reconnection_without_subscription_gets_no_data(void)
{
    watch_connects(CONN_HANDLE);
    watch_subscribes();
    watch_disconnects();

    watch_connects(CONN_HANDLE);
    send_measurement();
    TEST_ASSERT_EQUAL_INT(0, s_notify_calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_first_connection_subscribed_after_connect_gets_data);
    RUN_TEST(test_reconnection_subscribed_before_connect_gets_data);
    RUN_TEST(test_reconnection_without_subscription_gets_no_data);
    return UNITY_END();
}
