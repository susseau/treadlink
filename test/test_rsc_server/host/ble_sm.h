#pragma once

#include "host/ble_hs.h"

#define BLE_SM_IOACT_NUMCMP 4

struct ble_sm_io {
    uint8_t action;
    uint8_t numcmp_accept;
};

int ble_sm_inject_io(uint16_t conn_handle, struct ble_sm_io *pkey);
