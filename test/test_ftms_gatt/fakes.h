#pragma once

#include <stdbool.h>
#include <stdint.h>

// Fakes under ftms_gatt.c and ftms_cmd.c: a NimBLE GATT client talking to a fake treadmill,
// the ble_ftms_client.c functions, FreeRTOS, the clock and the event log.
// Tests read and set this state directly; fakes_reset clears it.
// fakes_gatt.c: NimBLE and ble_ftms_client.c; fakes_rtos.c: FreeRTOS, clock, event log.

// Attribute table of the fake treadmill: FTMS service with Treadmill Data (0x2ACD),
// Supported Speed Range (0x2AD4) and Control Point (0x2AD9)
#define TREADMILL_DATA_HANDLE 3
#define TREADMILL_DATA_CCCD_HANDLE 4
#define SPEED_RANGE_HANDLE 6
#define CONTROL_POINT_HANDLE 8
#define CONTROL_POINT_CCCD_HANDLE 9

#define MAX_RECORDED 16
#define LOG_TEXT_SIZE 96

typedef struct {
    bool has_speed_range;
    uint8_t speed_range[6];
    uint16_t speed_range_len;
    // ble_gattc_read result: nonzero means the read did not start
    int read_rc;
    // Status the read callback reports
    uint16_t read_status;
    // The read stays unanswered until the link is lost
    bool read_never_answers;
    // ble_hs_mbuf_to_flat result
    int mbuf_rc;
} fake_treadmill_t;

typedef struct {
    uint16_t handle;
    uint8_t bytes[4];
    uint16_t len;
} gatt_write_t;

extern fake_treadmill_t s_treadmill;
// Writes NimBLE accepted, in order
extern gatt_write_t s_gatt_writes[MAX_RECORDED];
extern int s_gatt_write_count;
extern uint16_t s_read_handles[MAX_RECORDED];
extern int s_read_count;
extern bool s_link_up;
extern int s_terminate_link_calls;
extern uint32_t s_now_ms;
extern char s_log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
extern int s_log_count;

void fakes_reset(void);
// The fakes_gatt.c part of fakes_reset
void fakes_gatt_reset(void);
// Answers the started GATT procedures as the fake treadmill, also those started by the answers
void host_run(void);
// NimBLE fails every unanswered procedure with BLE_HS_ENOTCONN before it reports the disconnect
void fail_pending_procedures(void);
// One pass of the ftms_cmd tick task
void run_tick(void);
bool mutex_is_held(void);
