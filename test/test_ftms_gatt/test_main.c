// GATT chain of the treadmill link: ftms_gatt.c and ftms_cmd.c against a fake NimBLE client and a fake treadmill, from discovery through the Supported Speed Range read to Request Control or the link close; setUp resets the fakes and both modules, nothing else to clean up.
// Run: pio test -e native -f test_ftms_gatt
#include <string.h>
#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory; its callbacks leave
// parameters unused as ESP-IDF builds allow
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "../../components/ble_ftms_client/ftms_gatt.c"
#include "../../components/ble_ftms_client/ftms_cmd.c"
#pragma GCC diagnostic pop

#include "fakes.h"

#define SELF_TEST_LOG "Treadmill in self-test (speed range 0), reconnecting"

static int s_data_count;
static ftms_treadmill_data_t s_last_data;

static void record_data(const ftms_treadmill_data_t *data)
{
    s_data_count++;
    s_last_data = *data;
}

void setUp(void)
{
    fakes_reset();
    s_data_count = 0;
    TEST_ASSERT_EQUAL_INT(ESP_OK, ftms_cmd_init());
    ftms_gatt_init(record_data);
}

void tearDown(void)
{
    TEST_ASSERT_FALSE_MESSAGE(mutex_is_held(), "mutex left held");
}

// The treadmill answers every procedure of the new link, up to what the test holds back
static void connect(uint16_t conn_handle)
{
    s_link_up = true;
    ftms_gatt_start(conn_handle);
    host_run();
}

// What ble_ftms_client.c and main.c do on BLE_GAP_EVENT_DISCONNECT, after NimBLE failed
// the procedures in progress
static void lose_link(void)
{
    fail_pending_procedures();
    ftms_gatt_reset();
    ftms_cmd_on_disconnect();
}

static void set_max_speed(uint16_t units)
{
    s_treadmill.speed_range[2] = units & 0xFF;
    s_treadmill.speed_range[3] = units >> 8;
}

static void tick_at(uint32_t now_ms)
{
    s_now_ms = now_ms;
    run_tick();
}

static void notify(uint16_t handle, const uint8_t *data, uint16_t len)
{
    struct os_mbuf om = { .data = data, .len = len };
    const struct ble_gap_event event = { .notify_rx = { .om = &om, .attr_handle = handle } };
    ftms_gatt_on_notify_rx(&event);
}

static int control_point_write_count(void)
{
    int count = 0;
    for (int i = 0; i < s_gatt_write_count; i++) {
        if (s_gatt_writes[i].handle == CONTROL_POINT_HANDLE) {
            count++;
        }
    }
    return count;
}

static int log_count_of(const char *text)
{
    int count = 0;
    for (int i = 0; i < s_log_count; i++) {
        if (strcmp(s_log_texts[i], text) == 0) {
            count++;
        }
    }
    return count;
}

static void assert_write(int index, uint16_t handle, const uint8_t *bytes, uint16_t len)
{
    TEST_ASSERT_TRUE_MESSAGE(index < s_gatt_write_count, "GATT write missing");
    TEST_ASSERT_EQUAL_UINT16(handle, s_gatt_writes[index].handle);
    TEST_ASSERT_EQUAL_UINT16(len, s_gatt_writes[index].len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, s_gatt_writes[index].bytes, len);
}

// Request Control is the last write and the only one to the Control Point
static void assert_request_control_sent_once(void)
{
    static const uint8_t request_control[] = { 0x00 };
    TEST_ASSERT_EQUAL_INT(1, control_point_write_count());
    assert_write(s_gatt_write_count - 1, CONTROL_POINT_HANDLE, request_control, 1);
    TEST_ASSERT_EQUAL_INT(FTMS_CP_REQUESTING, ftms_cmd_control_status().control);
}

static void assert_no_control_point_write(void)
{
    TEST_ASSERT_EQUAL_INT(0, control_point_write_count());
    TEST_ASSERT_EQUAL_INT(FTMS_CP_UNSUPPORTED, ftms_cmd_control_status().control);
}

static void test_speed_range_is_read_after_control_point_subscription(void)
{
    static const uint8_t notifications_on[] = { 0x01, 0x00 };
    static const uint8_t indications_on[] = { 0x02, 0x00 };

    connect(1);

    assert_write(0, TREADMILL_DATA_CCCD_HANDLE, notifications_on, 2);
    assert_write(1, CONTROL_POINT_CCCD_HANDLE, indications_on, 2);
    TEST_ASSERT_EQUAL_INT(1, s_read_count);
    TEST_ASSERT_EQUAL_UINT16(SPEED_RANGE_HANDLE, s_read_handles[0]);
    TEST_ASSERT_EQUAL_INT(3, s_gatt_write_count);
}

static void test_positive_speed_range_requests_control(void)
{
    connect(1);

    assert_request_control_sent_once();
    TEST_ASSERT_EQUAL_INT(1, log_count_of("Treadmill max speed 1600"));
}

static void test_grant_after_speed_range_gives_control(void)
{
    static const uint8_t grant[] = { 0x80, 0x00, 0x01 };
    connect(1);

    notify(CONTROL_POINT_HANDLE, grant, sizeof(grant));

    TEST_ASSERT_TRUE(ftms_cmd_has_control());
}

static void test_zero_speed_range_sends_no_request_control(void)
{
    set_max_speed(0);

    connect(1);

    assert_no_control_point_write();
    TEST_ASSERT_EQUAL_INT(1, log_count_of(SELF_TEST_LOG));
}

static void test_zero_speed_range_closes_link_once_after_3s(void)
{
    set_max_speed(0);
    connect(1);

    tick_at(2999);
    TEST_ASSERT_EQUAL_INT(0, s_terminate_link_calls);

    tick_at(3000);
    TEST_ASSERT_EQUAL_INT(1, s_terminate_link_calls);

    tick_at(3500);
    TEST_ASSERT_EQUAL_INT(1, s_terminate_link_calls);
    assert_no_control_point_write();
}

static void test_treadmill_data_streams_while_link_is_held(void)
{
    // flags: speed only; 3.00 km/h
    static const uint8_t packet[] = { 0x00, 0x00, 0x2C, 0x01 };
    set_max_speed(0);
    connect(1);

    notify(TREADMILL_DATA_HANDLE, packet, sizeof(packet));

    TEST_ASSERT_EQUAL_INT(1, s_data_count);
    TEST_ASSERT_EQUAL_UINT16(300, s_last_data.speed_001kmh);
}

static void test_reconnect_after_self_test_requests_control(void)
{
    set_max_speed(0);
    connect(1);
    tick_at(3000);
    lose_link();
    set_max_speed(1600);
    s_now_ms = 4000;

    connect(2);

    assert_request_control_sent_once();
    TEST_ASSERT_EQUAL_INT(1, log_count_of(SELF_TEST_LOG));
}

static void test_missing_speed_range_requests_control(void)
{
    s_treadmill.has_speed_range = false;

    connect(1);

    TEST_ASSERT_EQUAL_INT(0, s_read_count);
    assert_request_control_sent_once();
}

static void test_short_speed_range_requests_control(void)
{
    set_max_speed(0);
    s_treadmill.speed_range_len = 2;

    connect(1);

    assert_request_control_sent_once();
}

static void test_failed_speed_range_read_requests_control(void)
{
    set_max_speed(0);
    s_treadmill.read_status = 0x0102; // ATT error: read not permitted

    connect(1);

    assert_request_control_sent_once();
}

static void test_refused_speed_range_read_requests_control(void)
{
    set_max_speed(0);
    s_treadmill.read_rc = BLE_HS_EBUSY;

    connect(1);

    TEST_ASSERT_EQUAL_INT(1, s_read_count);
    assert_request_control_sent_once();
}

static void test_speed_range_without_data_requests_control(void)
{
    set_max_speed(0);
    s_treadmill.mbuf_rc = BLE_HS_EBUSY;

    connect(1);

    assert_request_control_sent_once();
}

static void test_read_failed_by_link_loss_leaves_no_retry(void)
{
    s_treadmill.read_never_answers = true;
    connect(1);
    assert_no_control_point_write();

    lose_link();
    tick_at(60000);

    assert_no_control_point_write();
    TEST_ASSERT_EQUAL_INT(0, s_terminate_link_calls);
}

static void test_read_failed_by_link_loss_leaves_next_link_in_self_test_alone(void)
{
    s_treadmill.read_never_answers = true;
    connect(1);
    lose_link();
    s_treadmill.read_never_answers = false;
    set_max_speed(0);
    s_now_ms = 10000;

    connect(2);
    tick_at(12999);

    assert_no_control_point_write();
    TEST_ASSERT_EQUAL_INT(0, s_terminate_link_calls);
    tick_at(13000);
    TEST_ASSERT_EQUAL_INT(1, s_terminate_link_calls);
    assert_no_control_point_write();
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_speed_range_is_read_after_control_point_subscription);
    RUN_TEST(test_positive_speed_range_requests_control);
    RUN_TEST(test_grant_after_speed_range_gives_control);
    RUN_TEST(test_zero_speed_range_sends_no_request_control);
    RUN_TEST(test_zero_speed_range_closes_link_once_after_3s);
    RUN_TEST(test_treadmill_data_streams_while_link_is_held);
    RUN_TEST(test_reconnect_after_self_test_requests_control);
    RUN_TEST(test_missing_speed_range_requests_control);
    RUN_TEST(test_short_speed_range_requests_control);
    RUN_TEST(test_failed_speed_range_read_requests_control);
    RUN_TEST(test_refused_speed_range_read_requests_control);
    RUN_TEST(test_speed_range_without_data_requests_control);
    RUN_TEST(test_read_failed_by_link_loss_leaves_no_retry);
    RUN_TEST(test_read_failed_by_link_loss_leaves_next_link_in_self_test_alone);
    return UNITY_END();
}
