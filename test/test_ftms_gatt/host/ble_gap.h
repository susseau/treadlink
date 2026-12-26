#pragma once

#include "host/ble_hs.h"

// Native stand-in for NimBLE host/ble_gap.h: only the notification event ftms_gatt.c reads
struct ble_gap_event {
    uint8_t type;
    union {
        struct {
            struct os_mbuf *om;
            uint16_t attr_handle;
            uint16_t conn_handle;
        } notify_rx;
    };
};
