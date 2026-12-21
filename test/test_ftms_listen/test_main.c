#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

// The ESP layer is built against the stand-in headers of this directory. Both files name their
// log tag TAG, and their callbacks leave parameters unused as ESP-IDF builds allow.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#define TAG STATE_TAG
#include "../../components/ble_ftms_client/ftms_state.c"
#undef TAG
#define TAG LISTEN_TAG
#include "../../components/ble_ftms_client/ftms_listen.c"
#undef TAG
#pragma GCC diagnostic pop

#include "event_log.h"
#include "host/ble_gap.h"
#include "nimble/nimble_port.h"
#include "fakes.h"

static const uint8_t TREADMILL_A[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
static const uint8_t TREADMILL_B[6] = {0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6};

// --- Fixtures ---

static int gap_event_stub(struct ble_gap_event *event, void *arg)
{
    (void)event;
    (void)arg;
    return 0;
}

static void assert_retry_armed_with(ble_npl_time_t expected_ticks)
{
    TEST_ASSERT_TRUE_MESSAGE(retry_is_armed(), "retry callout not armed");
    TEST_ASSERT_EQUAL_UINT32(expected_ticks, s_retry_callout->ticks);
}

static void assert_connect_call(int index, const uint8_t expected_addr[6], uint8_t expected_addr_type)
{
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_addr, s_connect_calls[index].addr, 6);
    TEST_ASSERT_EQUAL_UINT8(expected_addr_type, s_connect_calls[index].addr_type);
}

static void start_listening_to_a(void)
{
    ftms_listen_start(TREADMILL_A, 0);
    host_run();
}

// NimBLE refuses the listen for A once, which leaves the retry armed for 2 s
static void start_refused_listen_to_a(void)
{
    s_connect_rc = BLE_HS_EBUSY;
    start_listening_to_a();
    s_connect_rc = 0;
}

// A listen for A is pending in the controller
static void start_pending_listen_to_a(void)
{
    start_listening_to_a();
    s_conn_active = 1;
}

// The listen for A is pending and the host has asked NimBLE to cancel it for B
static void start_switch_to_b_during_listen(void)
{
    start_pending_listen_to_a();
    ftms_listen_start(TREADMILL_B, 1);
    host_run();
}

// NimBLE ends the pending procedure before it reports the cancel
static void report_listen_cancelled(void)
{
    s_conn_active = 0;
    ftms_listen_on_connect_failed(BLE_HS_EAPP);
}

// The link is in the connection table although no callback has reported it yet
static void put_link_in_conn_table(uint16_t conn_handle)
{
    s_find_conn_rc = 0;
    s_found_conn_handle = conn_handle;
}

// NimBLE removes the link from its table before it reports the disconnect
static bool report_link_down(uint16_t conn_handle)
{
    s_find_conn_rc = BLE_HS_ENOTCONN;
    return ftms_listen_on_link_down(conn_handle);
}

// The listen for A ended with a link and the handler took it to the given state
static void connect_to_a(ftms_state_t link_state)
{
    start_pending_listen_to_a();
    s_conn_active = 0;
    TEST_ASSERT_TRUE(ftms_listen_on_link_up(7));
    ftms_client_set_state(link_state);
}

// The listen for A is over and a scan from the panel runs
static void start_scan_after_listen_to_a(void)
{
    start_listening_to_a();
    s_conn_active = 0;
    ftms_client_scan_start();
    host_run();
}

// A was connected and Disconnect closed its link; Scan arrives before NimBLE reports the
// disconnect, so the link is still in the connection table, already closing
static void start_scan_while_reported_link_closes(void)
{
    connect_to_a(FTMS_STATE_STREAMING);
    ftms_client_disconnect();
    host_run();
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    put_link_in_conn_table(7);
    s_gap_terminate_rc = BLE_HS_EALREADY;

    ftms_client_scan_start();
    host_run();
}

static uint8_t scan_result_count(void)
{
    uint8_t count = 0xFF;
    ftms_client_get_scan_results(&count);
    return count;
}

void setUp(void)
{
    memset(s_connect_calls, 0, sizeof(s_connect_calls));
    s_connect_call_count = 0;
    s_connect_rc = 0;
    s_conn_active = 0;
    s_conn_cancel_calls = 0;
    s_conn_cancel_rc = 0;
    s_disc_cancel_calls = 0;
    s_disc_cancel_rc = 0;
    s_find_conn_rc = BLE_HS_ENOTCONN;
    s_found_conn_handle = 0;
    s_gap_terminate_calls = 0;
    s_gap_terminate_handle = 0;
    s_gap_terminate_rc = 0;
    s_gap_call_count = 0;
    scan_unit_reset();
    memset(&s_host_queue, 0, sizeof(s_host_queue));
    s_retry_callout = NULL;
    s_begin_session_calls = 0;
    s_terminate_link_calls = 0;
    s_terminate_link_result = ESP_OK;
    s_discovery_done_calls = 0;
    memset(&s_log_ring, 0, sizeof(s_log_ring));

    ftms_state_init();
    ftms_client_set_state_cb(NULL);
    ftms_client_set_state(FTMS_STATE_IDLE);
    // Init returns the listen module to its initial state, so tests do not depend on each other
    ftms_listen_init(gap_event_stub);
}

void tearDown(void)
{
}

// --- Tests ---

void test_start_listens_forever_with_duty_cycle(void)
{
    esp_err_t err = ftms_listen_start(TREADMILL_A, 0);

    TEST_ASSERT_EQUAL_INT(ESP_OK, err);
    TEST_ASSERT_EQUAL_INT(0, s_connect_call_count);

    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    assert_connect_call(0, TREADMILL_A, 0);
    TEST_ASSERT_EQUAL_INT32(BLE_HS_FOREVER, s_connect_calls[0].duration_ms);
    // 300 ms and 30 ms in units of 0.625 ms
    TEST_ASSERT_EQUAL_UINT16(480, s_connect_calls[0].scan_itvl);
    TEST_ASSERT_EQUAL_UINT16(48, s_connect_calls[0].scan_window);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    assert_last_log("Listening for 66:55:44:33:22:11");
}

void test_latest_request_wins(void)
{
    ftms_listen_start(TREADMILL_A, 0);
    ftms_listen_start(TREADMILL_B, 1);

    TEST_ASSERT_EQUAL_INT(1, s_host_queue.count);

    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    assert_connect_call(0, TREADMILL_B, 1);
}

void test_refused_start_retries_after_2s(void)
{
    s_connect_rc = BLE_HS_EBUSY;

    ftms_listen_start(TREADMILL_A, 0);
    host_run();

    assert_retry_armed_with(2000);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    assert_last_log("Listen refused for 66:55:44:33:22:11 (rc=15)");
}

void test_start_begins_session_on_host(void)
{
    ftms_listen_start(TREADMILL_A, 0);

    TEST_ASSERT_EQUAL_INT(0, s_begin_session_calls);

    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_begin_session_calls);
}

void test_switch_waits_for_cancel(void)
{
    start_switch_to_b_during_listen();

    TEST_ASSERT_EQUAL_INT(1, s_conn_cancel_calls);
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    TEST_ASSERT_EQUAL_INT(1, s_begin_session_calls);

    report_listen_cancelled();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_B, 1);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    TEST_ASSERT_EQUAL_INT(2, s_begin_session_calls);
}

void test_link_won_before_switch_keeps_session(void)
{
    start_listening_to_a();
    ftms_client_set_state(FTMS_STATE_STREAMING);

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_begin_session_calls);
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_STREAMING, ftms_client_get_state());
    assert_last_log("Connect refused: treadmill connected");
}

void test_connect_while_scanning_stops_scan_first(void)
{
    ftms_client_set_state(FTMS_STATE_SCANNING);
    s_disc_cancel_rc = 0;

    ftms_listen_start(TREADMILL_A, 0);
    host_run();

    TEST_ASSERT_EQUAL_INT(2, s_gap_call_count);
    TEST_ASSERT_EQUAL_STRING("ble_gap_disc_cancel", s_gap_calls[0]);
    TEST_ASSERT_EQUAL_STRING("ble_gap_connect", s_gap_calls[1]);
    assert_connect_call(0, TREADMILL_A, 0);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
}

// The scan ran out just before the request reached the host
void test_connect_after_scan_already_ended_listens(void)
{
    ftms_client_set_state(FTMS_STATE_SCANNING);
    s_disc_cancel_rc = BLE_HS_EALREADY;

    ftms_listen_start(TREADMILL_A, 0);
    host_run();

    TEST_ASSERT_EQUAL_INT(2, s_gap_call_count);
    TEST_ASSERT_EQUAL_STRING("ble_gap_disc_cancel", s_gap_calls[0]);
    TEST_ASSERT_EQUAL_STRING("ble_gap_connect", s_gap_calls[1]);
    assert_connect_call(0, TREADMILL_A, 0);
    TEST_ASSERT_EQUAL_INT(1, s_begin_session_calls);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    TEST_ASSERT_FALSE(retry_is_armed());
}

void test_connect_refused_when_scan_stop_fails(void)
{
    ftms_client_set_state(FTMS_STATE_SCANNING);
    s_disc_cancel_rc = BLE_HS_EBUSY;

    ftms_listen_start(TREADMILL_A, 0);
    host_run();

    TEST_ASSERT_EQUAL_INT(0, s_connect_call_count);
    TEST_ASSERT_EQUAL_INT(0, s_begin_session_calls);
    TEST_ASSERT_FALSE(retry_is_armed());
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
    assert_last_log("Scan stop failed (rc=15)");
}

void test_link_lost_relistens_at_once(void)
{
    start_listening_to_a();
    ftms_listen_on_connected();
    ftms_client_set_state(FTMS_STATE_STREAMING);

    ftms_listen_on_link_lost();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());

    ftms_listen_resume();

    assert_retry_armed_with(0);

    expire_retry();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_A, 0);
    TEST_ASSERT_EQUAL_INT32(BLE_HS_FOREVER, s_connect_calls[1].duration_ms);
}

void test_connect_failed_retries_after_2s(void)
{
    start_listening_to_a();

    ftms_listen_on_connect_failed(BLE_HS_ETIMEOUT);

    assert_retry_armed_with(2000);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    assert_last_log("Listen ended (status=13)");
}

void test_retry_skips_while_procedure_pending(void)
{
    start_refused_listen_to_a();
    assert_retry_armed_with(2000);
    s_conn_active = 1;

    expire_retry();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
}

void test_stale_retry_while_rearmed_is_ignored(void)
{
    start_refused_listen_to_a();
    assert_retry_armed_with(2000);

    deliver_stale_retry();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);

    expire_retry();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_A, 0);
}

void test_disconnect_ignores_queued_retry(void)
{
    start_refused_listen_to_a();
    TEST_ASSERT_TRUE_MESSAGE(retry_is_armed(), "retry callout not armed");
    s_conn_active = 0;
    s_conn_cancel_rc = BLE_HS_EALREADY;

    esp_err_t err = ftms_client_disconnect();
    host_run();
    deliver_stale_retry();

    TEST_ASSERT_EQUAL_INT(ESP_OK, err);
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
}

void test_link_won_during_cancel_is_dropped_before_switch(void)
{
    start_switch_to_b_during_listen();
    s_conn_active = 0;

    bool link_kept = ftms_listen_on_link_up(7);

    TEST_ASSERT_FALSE(link_kept);
    TEST_ASSERT_EQUAL_INT(1, s_gap_terminate_calls);
    TEST_ASSERT_EQUAL_UINT16(7, s_gap_terminate_handle);
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);

    bool link_was_dropped = report_link_down(7);

    TEST_ASSERT_TRUE(link_was_dropped);
    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_B, 1);
}

void test_refused_drop_of_won_link_drops_request(void)
{
    start_switch_to_b_during_listen();
    s_conn_active = 0;
    s_gap_terminate_rc = BLE_HS_EBUSY;

    bool link_kept = ftms_listen_on_link_up(7);
    host_run();

    TEST_ASSERT_FALSE(link_kept);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    assert_last_log("Listen stop failed (rc=15)");
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
}

void test_disconnect_retries_drop_after_refusal(void)
{
    start_switch_to_b_during_listen();
    s_conn_active = 0;
    s_gap_terminate_rc = BLE_HS_EBUSY;
    ftms_listen_on_link_up(7);
    put_link_in_conn_table(7);
    s_gap_terminate_rc = 0;

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(2, s_gap_terminate_calls);
    TEST_ASSERT_EQUAL_UINT16(7, s_gap_terminate_handle);

    bool link_was_dropped = report_link_down(7);

    TEST_ASSERT_TRUE(link_was_dropped);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
}

void test_unreported_link_is_dropped_before_switch(void)
{
    start_listening_to_a();
    put_link_in_conn_table(7);

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_gap_terminate_calls);
    TEST_ASSERT_EQUAL_UINT16(7, s_gap_terminate_handle);
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);

    bool link_was_dropped = report_link_down(7);

    TEST_ASSERT_TRUE(link_was_dropped);
    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_B, 1);
}

void test_unreported_link_already_terminating_waits(void)
{
    start_listening_to_a();
    put_link_in_conn_table(7);
    s_gap_terminate_rc = BLE_HS_EALREADY;

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);

    report_link_down(7);

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_B, 1);
}

void test_refused_terminate_drops_request(void)
{
    start_listening_to_a();
    put_link_in_conn_table(7);
    s_gap_terminate_rc = BLE_HS_EBUSY;

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    assert_connect_call(0, TREADMILL_A, 0);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    assert_last_log("Listen stop failed (rc=15)");

    TEST_ASSERT_FALSE(ftms_listen_on_link_up(7));
}

void test_refused_cancel_drops_request(void)
{
    s_conn_cancel_rc = BLE_HS_EBUSY;

    start_switch_to_b_during_listen();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    assert_last_log("Listen stop failed (rc=15)");

    report_listen_cancelled();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    TEST_ASSERT_FALSE(retry_is_armed());
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
}

// The handler never reported this link, so its disconnect must not reach the connection callback
void test_late_link_after_refused_cancel_is_dropped_silently(void)
{
    s_conn_cancel_rc = BLE_HS_EBUSY;
    start_switch_to_b_during_listen();
    s_conn_active = 0;

    bool link_kept = ftms_listen_on_link_up(7);

    TEST_ASSERT_FALSE(link_kept);
    TEST_ASSERT_EQUAL_INT(1, s_gap_terminate_calls);
    TEST_ASSERT_EQUAL_UINT16(7, s_gap_terminate_handle);

    bool link_was_dropped = report_link_down(7);

    TEST_ASSERT_TRUE(link_was_dropped);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
}

// The handler reported this link as connected, so its disconnect must reach the connection callback
void test_reported_link_closing_before_scan_reports_disconnect(void)
{
    start_scan_while_reported_link_closes();

    TEST_ASSERT_EQUAL_INT(1, s_gap_terminate_calls);
    TEST_ASSERT_EQUAL_UINT16(7, s_gap_terminate_handle);
    TEST_ASSERT_EQUAL_INT(0, scan_unit_disc_calls());

    bool link_was_dropped = report_link_down(7);

    TEST_ASSERT_FALSE(link_was_dropped);
    TEST_ASSERT_EQUAL_INT(1, scan_unit_disc_calls());
}

// The handler goes on to tear the reported link down after the scan has already started
void test_scan_started_at_link_down_survives_teardown(void)
{
    start_scan_while_reported_link_closes();
    report_link_down(7);

    ftms_listen_on_link_lost();
    ftms_listen_resume();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
    TEST_ASSERT_FALSE(retry_is_armed());
}

void test_switch_refused_with_live_link_keeps_relisten(void)
{
    connect_to_a(FTMS_STATE_STREAMING);

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(0, s_conn_cancel_calls);
    assert_last_log("Connect refused: treadmill connected");

    ftms_listen_on_link_lost();
    ftms_listen_resume();
    expire_retry();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_A, 0);
}

void test_latest_request_after_cancel_wins(void)
{
    start_switch_to_b_during_listen();
    ftms_client_disconnect();
    host_run();

    report_listen_cancelled();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    assert_connect_call(0, TREADMILL_A, 0);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
}

void test_stale_retry_after_switch_is_ignored(void)
{
    start_refused_listen_to_a();
    assert_retry_armed_with(2000);

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
    assert_connect_call(1, TREADMILL_B, 1);

    deliver_stale_retry();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);
}

void test_stale_retry_after_refused_switch_waits_2s(void)
{
    start_refused_listen_to_a();
    s_connect_rc = BLE_HS_EBUSY;

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    assert_retry_armed_with(2000);

    deliver_stale_retry();

    TEST_ASSERT_EQUAL_INT(2, s_connect_call_count);

    s_connect_rc = 0;
    expire_retry();

    TEST_ASSERT_EQUAL_INT(3, s_connect_call_count);
    assert_connect_call(2, TREADMILL_B, 1);
}

void test_disconnect_stops_discovery_on_host(void)
{
    connect_to_a(FTMS_STATE_DISCOVERING);

    esp_err_t err = ftms_client_disconnect();

    TEST_ASSERT_EQUAL_INT(ESP_OK, err);
    TEST_ASSERT_EQUAL_INT(0, s_discovery_done_calls);
    TEST_ASSERT_EQUAL_INT(0, s_terminate_link_calls);

    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_discovery_done_calls);
    TEST_ASSERT_EQUAL_INT(1, s_terminate_link_calls);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
}

void test_disconnect_reports_failed_close(void)
{
    connect_to_a(FTMS_STATE_DISCOVERING);
    s_terminate_link_result = ESP_FAIL;

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_DISCOVERING, ftms_client_get_state());
    assert_last_log("Disconnect failed");
}

void test_disconnect_refused_cancel_waits_for_event(void)
{
    start_pending_listen_to_a();
    s_conn_cancel_rc = BLE_HS_EBUSY;

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
    assert_last_log("Listen stop failed (rc=15)");
    TEST_ASSERT_FALSE(retry_is_armed());

    report_listen_cancelled();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    TEST_ASSERT_FALSE(retry_is_armed());
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
}

void test_disconnect_in_retry_pause_goes_idle(void)
{
    start_refused_listen_to_a();
    assert_retry_armed_with(2000);

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    TEST_ASSERT_EQUAL_INT(0, s_conn_cancel_calls);
    TEST_ASSERT_EQUAL_INT(0, s_gap_terminate_calls);
}

void test_scan_waits_for_cancel(void)
{
    start_pending_listen_to_a();

    esp_err_t err = ftms_client_scan_start();

    TEST_ASSERT_EQUAL_INT(ESP_OK, err);

    host_run();

    TEST_ASSERT_EQUAL_INT(0, scan_unit_disc_calls());

    report_listen_cancelled();

    TEST_ASSERT_EQUAL_INT(1, scan_unit_disc_calls());
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
}

void test_replaced_scan_leaves_no_stale_results(void)
{
    start_pending_listen_to_a();
    scan_unit_seed_result();

    esp_err_t err = ftms_client_scan_start();

    TEST_ASSERT_EQUAL_INT(ESP_OK, err);
    TEST_ASSERT_EQUAL_UINT8(0, scan_result_count());

    ftms_client_disconnect();
    host_run();
    report_listen_cancelled();

    TEST_ASSERT_EQUAL_INT(0, scan_unit_disc_calls());
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    TEST_ASSERT_EQUAL_UINT8(0, scan_result_count());
}

void test_stop_cancels_running_scan(void)
{
    start_listening_to_a();
    s_conn_active = 0;

    ftms_client_scan_start();
    host_run();

    TEST_ASSERT_EQUAL_INT(1, scan_unit_disc_calls());
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_disc_cancel_calls);
    TEST_ASSERT_EQUAL_INT(3, s_gap_call_count);
    TEST_ASSERT_EQUAL_STRING("ble_gap_disc", s_gap_calls[1]);
    TEST_ASSERT_EQUAL_STRING("ble_gap_disc_cancel", s_gap_calls[2]);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
}

void test_refused_scan_stop_keeps_scanning(void)
{
    start_scan_after_listen_to_a();
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
    s_disc_cancel_rc = BLE_HS_EBUSY;

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
    assert_last_log("Scan stop failed (rc=15)");
}

void test_scan_stop_retry_after_refusal(void)
{
    start_scan_after_listen_to_a();
    s_disc_cancel_rc = BLE_HS_EBUSY;
    ftms_client_disconnect();
    host_run();
    s_disc_cancel_rc = 0;

    ftms_client_disconnect();
    host_run();

    TEST_ASSERT_EQUAL_INT(2, s_disc_cancel_calls);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
}

void test_switch_after_scan_stops_scan_first(void)
{
    start_scan_after_listen_to_a();
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(4, s_gap_call_count);
    TEST_ASSERT_EQUAL_STRING("ble_gap_connect", s_gap_calls[0]);
    TEST_ASSERT_EQUAL_STRING("ble_gap_disc", s_gap_calls[1]);
    TEST_ASSERT_EQUAL_STRING("ble_gap_disc_cancel", s_gap_calls[2]);
    TEST_ASSERT_EQUAL_STRING("ble_gap_connect", s_gap_calls[3]);
    assert_connect_call(0, TREADMILL_A, 0);
    assert_connect_call(1, TREADMILL_B, 1);
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_RECONNECTING, ftms_client_get_state());
}

void test_switch_refused_when_scan_stop_fails(void)
{
    start_scan_after_listen_to_a();
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
    s_disc_cancel_rc = BLE_HS_EBUSY;
    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    TEST_ASSERT_EQUAL_INT(1, s_begin_session_calls);

    ftms_listen_start(TREADMILL_B, 1);
    host_run();

    TEST_ASSERT_EQUAL_INT(1, s_connect_call_count);
    TEST_ASSERT_EQUAL_INT(1, s_begin_session_calls);
    TEST_ASSERT_FALSE(retry_is_armed());
    TEST_ASSERT_EQUAL_INT(FTMS_STATE_SCANNING, ftms_client_get_state());
    assert_last_log("Scan stop failed (rc=15)");
}

void test_scan_start_refused_by_host_logs(void)
{
    start_listening_to_a();
    s_conn_active = 0;
    scan_unit_set_disc_rc(BLE_HS_EBUSY);

    esp_err_t err = ftms_client_scan_start();

    TEST_ASSERT_EQUAL_INT(ESP_OK, err);

    host_run();

    TEST_ASSERT_EQUAL_INT(FTMS_STATE_IDLE, ftms_client_get_state());
    assert_last_log("Scan start failed");
}

void test_scan_refused_with_live_link(void)
{
    connect_to_a(FTMS_STATE_STREAMING);

    esp_err_t err = ftms_client_scan_start();

    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, err);
    TEST_ASSERT_EQUAL_INT(0, s_host_queue.count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_start_listens_forever_with_duty_cycle);
    RUN_TEST(test_latest_request_wins);
    RUN_TEST(test_refused_start_retries_after_2s);
    RUN_TEST(test_start_begins_session_on_host);
    RUN_TEST(test_switch_waits_for_cancel);
    RUN_TEST(test_link_won_before_switch_keeps_session);
    RUN_TEST(test_connect_while_scanning_stops_scan_first);
    RUN_TEST(test_connect_after_scan_already_ended_listens);
    RUN_TEST(test_connect_refused_when_scan_stop_fails);
    RUN_TEST(test_link_lost_relistens_at_once);
    RUN_TEST(test_connect_failed_retries_after_2s);
    RUN_TEST(test_retry_skips_while_procedure_pending);
    RUN_TEST(test_stale_retry_while_rearmed_is_ignored);
    RUN_TEST(test_disconnect_ignores_queued_retry);
    RUN_TEST(test_link_won_during_cancel_is_dropped_before_switch);
    RUN_TEST(test_refused_drop_of_won_link_drops_request);
    RUN_TEST(test_disconnect_retries_drop_after_refusal);
    RUN_TEST(test_unreported_link_is_dropped_before_switch);
    RUN_TEST(test_unreported_link_already_terminating_waits);
    RUN_TEST(test_refused_terminate_drops_request);
    RUN_TEST(test_refused_cancel_drops_request);
    RUN_TEST(test_late_link_after_refused_cancel_is_dropped_silently);
    RUN_TEST(test_reported_link_closing_before_scan_reports_disconnect);
    RUN_TEST(test_scan_started_at_link_down_survives_teardown);
    RUN_TEST(test_switch_refused_with_live_link_keeps_relisten);
    RUN_TEST(test_latest_request_after_cancel_wins);
    RUN_TEST(test_stale_retry_after_switch_is_ignored);
    RUN_TEST(test_stale_retry_after_refused_switch_waits_2s);
    RUN_TEST(test_disconnect_stops_discovery_on_host);
    RUN_TEST(test_disconnect_reports_failed_close);
    RUN_TEST(test_disconnect_refused_cancel_waits_for_event);
    RUN_TEST(test_disconnect_in_retry_pause_goes_idle);
    RUN_TEST(test_scan_waits_for_cancel);
    RUN_TEST(test_replaced_scan_leaves_no_stale_results);
    RUN_TEST(test_stop_cancels_running_scan);
    RUN_TEST(test_refused_scan_stop_keeps_scanning);
    RUN_TEST(test_scan_stop_retry_after_refusal);
    RUN_TEST(test_switch_after_scan_stops_scan_first);
    RUN_TEST(test_switch_refused_when_scan_stop_fails);
    RUN_TEST(test_scan_start_refused_by_host_logs);
    RUN_TEST(test_scan_refused_with_live_link);
    return UNITY_END();
}
