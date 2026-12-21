#pragma once

#include <stdint.h>

// Native stand-in for NimBLE host/ble_hs.h: the values of the real header
#define BLE_HS_FOREVER INT32_MAX

#define BLE_HS_EALREADY 2
#define BLE_HS_EAPP 9
#define BLE_HS_ETIMEOUT 13
#define BLE_HS_EBUSY 15

#define BLE_OWN_ADDR_PUBLIC 0x00

typedef struct {
    uint8_t type;
    uint8_t val[6];
} ble_addr_t;
