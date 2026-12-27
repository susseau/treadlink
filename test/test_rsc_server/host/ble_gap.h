#pragma once

#include "host/ble_hs.h"

#define BLE_GAP_CONN_MODE_UND 2
#define BLE_GAP_DISC_MODE_GEN 2
#define BLE_GAP_REPEAT_PAIRING_RETRY 1

#define BLE_GAP_EVENT_CONNECT 0
#define BLE_GAP_EVENT_DISCONNECT 1
#define BLE_GAP_EVENT_ADV_COMPLETE 9
#define BLE_GAP_EVENT_ENC_CHANGE 10
#define BLE_GAP_EVENT_PASSKEY_ACTION 11
#define BLE_GAP_EVENT_SUBSCRIBE 14
#define BLE_GAP_EVENT_REPEAT_PAIRING 17

struct ble_gap_conn_desc {
    ble_addr_t peer_id_addr;
};

struct ble_gap_adv_params {
    uint8_t conn_mode;
    uint8_t disc_mode;
    uint16_t itvl_min;
    uint16_t itvl_max;
};

struct ble_gap_event {
    uint8_t type;
    union {
        struct { int status; uint16_t conn_handle; } connect;
        struct { int reason; } disconnect;
        struct { int status; } enc_change;
        struct { struct { uint8_t action; } params; uint16_t conn_handle; } passkey;
        struct { uint16_t conn_handle; uint16_t attr_handle; uint8_t cur_notify : 1; } subscribe;
        struct { uint16_t conn_handle; } repeat_pairing;
    };
};

typedef int ble_gap_event_fn(struct ble_gap_event *event, void *arg);

int ble_gap_conn_find(uint16_t handle, struct ble_gap_conn_desc *out_desc);
int ble_gap_adv_set_fields(const struct ble_hs_adv_fields *fields);
int ble_gap_adv_rsp_set_fields(const struct ble_hs_adv_fields *fields);
int ble_gap_adv_start(uint8_t own_addr_type, const ble_addr_t *direct_addr, int32_t duration_ms,
                      const struct ble_gap_adv_params *params, ble_gap_event_fn *cb, void *cb_arg);
