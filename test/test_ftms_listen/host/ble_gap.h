#pragma once

#include "host/ble_hs.h"
#include <stdint.h>

// Native stand-in for NimBLE host/ble_gap.h: the GAP calls are fakes of test_main.c, the scan
// start is a fake of scan_unit.c

// Units of 0.625 ms (scan) and 1.25 ms (connection interval), as in NimBLE
#define BLE_GAP_SCAN_ITVL_MS(t) ((t) * 1000 / 625)
#define BLE_GAP_SCAN_WIN_MS(t) ((t) * 1000 / 625)
#define BLE_GAP_CONN_ITVL_MS(t) ((t) * 1000 / 1250)

#define BLE_GAP_INITIAL_CONN_ITVL_MIN BLE_GAP_CONN_ITVL_MS(30)
#define BLE_GAP_INITIAL_CONN_ITVL_MAX BLE_GAP_CONN_ITVL_MS(50)
#define BLE_GAP_INITIAL_CONN_LATENCY 0
#define BLE_GAP_INITIAL_SUPERVISION_TIMEOUT 0x0100
#define BLE_GAP_INITIAL_CONN_MIN_CE_LEN 0x0000
#define BLE_GAP_INITIAL_CONN_MAX_CE_LEN 0x0000

struct ble_gap_conn_params {
    uint16_t scan_itvl;
    uint16_t scan_window;
    uint16_t itvl_min;
    uint16_t itvl_max;
    uint16_t latency;
    uint16_t supervision_timeout;
    uint16_t min_ce_len;
    uint16_t max_ce_len;
};

struct ble_gap_conn_desc {
    uint16_t conn_handle;
};

struct ble_gap_disc_params {
    uint16_t itvl;
    uint16_t window;
    uint8_t filter_policy;
    uint8_t limited : 1;
    uint8_t passive : 1;
    uint8_t filter_duplicates : 1;
};

struct ble_gap_disc_desc {
    ble_addr_t addr;
    int8_t rssi;
    const uint8_t *data;
    uint8_t length_data;
};

#define BLE_GAP_EVENT_DISC 7
#define BLE_GAP_EVENT_DISC_COMPLETE 8

struct ble_gap_event {
    uint8_t type;
    union {
        struct ble_gap_disc_desc disc;
    };
};

typedef int ble_gap_event_fn(struct ble_gap_event *event, void *arg);

int ble_gap_connect(uint8_t own_addr_type, const ble_addr_t *peer_addr, int32_t duration_ms,
                    const struct ble_gap_conn_params *params, ble_gap_event_fn *cb, void *cb_arg);
int ble_gap_conn_active(void);
int ble_gap_conn_cancel(void);
int ble_gap_conn_find_by_addr(const ble_addr_t *addr, struct ble_gap_conn_desc *out_desc);
int ble_gap_terminate(uint16_t conn_handle, uint8_t hci_reason);
int ble_gap_disc(uint8_t own_addr_type, int32_t duration_ms,
                 const struct ble_gap_disc_params *disc_params, ble_gap_event_fn *cb, void *cb_arg);
int ble_gap_disc_cancel(void);
