#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "fakes.h"

// --- GAP fakes ---

connect_call_t s_connect_calls[MAX_RECORDED_CALLS];
int s_connect_call_count;
int s_connect_rc;
int s_conn_active;
int s_conn_cancel_calls;
int s_conn_cancel_rc;
int s_disc_cancel_calls;
int s_disc_cancel_rc;
// The connection table: BLE_HS_ENOTCONN while it holds no link to the treadmill
int s_find_conn_rc;
uint16_t s_found_conn_handle;
int s_gap_terminate_calls;
uint16_t s_gap_terminate_handle;
int s_gap_terminate_rc;
// Names of the GAP calls that act on the controller, in the order they were made
const char *s_gap_calls[MAX_RECORDED_CALLS];
int s_gap_call_count;

// Also called by the scan start fake of scan_unit.c
void record_gap_call(const char *name)
{
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(MAX_RECORDED_CALLS, s_gap_call_count, "too many GAP calls");
    s_gap_calls[s_gap_call_count++] = name;
}

int ble_gap_connect(uint8_t own_addr_type, const ble_addr_t *peer_addr, int32_t duration_ms,
                    const struct ble_gap_conn_params *params, ble_gap_event_fn *cb, void *cb_arg)
{
    (void)own_addr_type;
    (void)cb;
    (void)cb_arg;
    record_gap_call("ble_gap_connect");
    connect_call_t *call = &s_connect_calls[s_connect_call_count++];
    memcpy(call->addr, peer_addr->val, 6);
    call->addr_type = peer_addr->type;
    call->duration_ms = duration_ms;
    call->scan_itvl = params ? params->scan_itvl : 0;
    call->scan_window = params ? params->scan_window : 0;
    return s_connect_rc;
}

int ble_gap_conn_active(void)
{
    return s_conn_active;
}

int ble_gap_conn_cancel(void)
{
    record_gap_call("ble_gap_conn_cancel");
    s_conn_cancel_calls++;
    return s_conn_cancel_rc;
}

int ble_gap_disc_cancel(void)
{
    record_gap_call("ble_gap_disc_cancel");
    s_disc_cancel_calls++;
    return s_disc_cancel_rc;
}

int ble_gap_conn_find_by_addr(const ble_addr_t *addr, struct ble_gap_conn_desc *out_desc)
{
    (void)addr;
    if (s_find_conn_rc == 0) {
        out_desc->conn_handle = s_found_conn_handle;
    }
    return s_find_conn_rc;
}

int ble_gap_terminate(uint16_t conn_handle, uint8_t hci_reason)
{
    (void)hci_reason;
    record_gap_call("ble_gap_terminate");
    s_gap_terminate_calls++;
    s_gap_terminate_handle = conn_handle;
    return s_gap_terminate_rc;
}

// --- Host queue and callout fakes ---

struct ble_npl_eventq s_host_queue;
// The module has one callout: the listen retry
struct ble_npl_callout *s_retry_callout;

struct ble_npl_eventq *nimble_port_get_dflt_eventq(void)
{
    return &s_host_queue;
}

void ble_npl_event_init(struct ble_npl_event *ev, ble_npl_event_fn *fn, void *arg)
{
    ev->fn = fn;
    ev->arg = arg;
}

void ble_npl_eventq_put(struct ble_npl_eventq *evq, struct ble_npl_event *ev)
{
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(BLE_NPL_EVENTQ_CAPACITY, evq->count, "host queue full");
    evq->events[evq->count++] = ev;
}

// The host task: runs the queue until it is empty, events queued meanwhile included
void host_run(void)
{
    while (s_host_queue.count > 0) {
        struct ble_npl_event *ev = s_host_queue.events[0];
        s_host_queue.count--;
        memmove(&s_host_queue.events[0], &s_host_queue.events[1],
                (size_t)s_host_queue.count * sizeof(s_host_queue.events[0]));
        ev->fn(ev);
    }
}

int ble_npl_callout_init(struct ble_npl_callout *co, struct ble_npl_eventq *evq,
                         ble_npl_event_fn *ev_cb, void *ev_arg)
{
    ble_npl_event_init(&co->ev, ev_cb, ev_arg);
    co->evq = evq;
    co->ticks = 0;
    co->active = false;
    s_retry_callout = co;
    return 0;
}

ble_npl_error_t ble_npl_callout_reset(struct ble_npl_callout *co, ble_npl_time_t ticks)
{
    co->ticks = ticks;
    co->active = true;
    return 0;
}

void ble_npl_callout_stop(struct ble_npl_callout *co)
{
    co->active = false;
}

bool ble_npl_callout_is_active(struct ble_npl_callout *co)
{
    return co->active;
}

ble_npl_time_t ble_npl_time_ms_to_ticks32(uint32_t ms)
{
    return ms;
}

bool retry_is_armed(void)
{
    return s_retry_callout != NULL && s_retry_callout->active;
}

// The retry timer ran out: its event reaches the host
void expire_retry(void)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(s_retry_callout, "no retry callout");
    s_retry_callout->active = false;
    s_retry_callout->ev.fn(&s_retry_callout->ev);
}

// An event the timer queued earlier reaches the host, whatever happened to the callout since
void deliver_stale_retry(void)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(s_retry_callout, "no retry callout");
    s_retry_callout->ev.fn(&s_retry_callout->ev);
}

// --- Fakes of ble_ftms_client.c ---

int s_begin_session_calls;
int s_terminate_link_calls;
esp_err_t s_terminate_link_result;
int s_discovery_done_calls;

void ftms_client_begin_session(void)
{
    s_begin_session_calls++;
}

esp_err_t ftms_client_terminate_link(void)
{
    s_terminate_link_calls++;
    return s_terminate_link_result;
}

void ftms_client_discovery_done(void)
{
    s_discovery_done_calls++;
}

// --- Event log on the real ring ---

event_log_ring_t s_log_ring;

void event_log(char level, const char *fmt, ...)
{
    char text[EVENT_LOG_TEXT_MAX];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    event_log_ring_append(&s_log_ring, level, text);
}

size_t event_log_snapshot(uint32_t after_id, event_log_entry_t *out, size_t max)
{
    return event_log_ring_snapshot(&s_log_ring, after_id, out, max);
}

uint32_t event_log_now_ms(void)
{
    return 0;
}

void assert_last_log(const char *expected_text)
{
    static event_log_entry_t entries[EVENT_LOG_CAPACITY];
    size_t count = event_log_snapshot(0, entries, EVENT_LOG_CAPACITY);
    TEST_ASSERT_GREATER_THAN_size_t_MESSAGE(0, count, "event log is empty");
    TEST_ASSERT_EQUAL_STRING(expected_text, entries[count - 1].text);
}
