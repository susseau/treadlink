#ifndef TEST_FTMS_LISTEN_FAKES_H
#define TEST_FTMS_LISTEN_FAKES_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "event_log.h"
#include "host/ble_gap.h"
#include "nimble/nimble_port.h"

// Fakes of the GAP, host queue, callout, ble_ftms_client.c and event log layers under ftms_listen.c.
// Tests read and set their state directly; setUp resets it.

#define MAX_RECORDED_CALLS 16

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    int32_t duration_ms;
    uint16_t scan_itvl;
    uint16_t scan_window;
} connect_call_t;

extern connect_call_t s_connect_calls[MAX_RECORDED_CALLS];
extern int s_connect_call_count;
extern int s_connect_rc;
extern int s_conn_active;
extern int s_conn_cancel_calls;
extern int s_conn_cancel_rc;
extern int s_disc_cancel_calls;
extern int s_disc_cancel_rc;
extern int s_find_conn_rc;
extern uint16_t s_found_conn_handle;
extern int s_gap_terminate_calls;
extern uint16_t s_gap_terminate_handle;
extern int s_gap_terminate_rc;
extern const char *s_gap_calls[MAX_RECORDED_CALLS];
extern int s_gap_call_count;
extern struct ble_npl_eventq s_host_queue;
extern struct ble_npl_callout *s_retry_callout;
extern int s_begin_session_calls;
extern int s_terminate_link_calls;
extern esp_err_t s_terminate_link_result;
extern int s_discovery_done_calls;
extern event_log_ring_t s_log_ring;
void host_run(void);
bool retry_is_armed(void);
void expire_retry(void);
void deliver_stale_retry(void);
void assert_last_log(const char *expected_text);

// Scan unit: ftms_scan.c with its GAP fakes, in scan_unit.c
void scan_unit_reset(void);
void scan_unit_set_disc_rc(int rc);
int scan_unit_disc_calls(void);
void scan_unit_seed_result(void);

#endif
