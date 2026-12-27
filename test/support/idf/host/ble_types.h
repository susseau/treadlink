#pragma once

#include <stdint.h>

// Native stand-in for the NimBLE UUID and address types, shared by the host/ble_hs.h of the tests
typedef struct {
    uint8_t type;
} ble_uuid_t;

typedef struct {
    ble_uuid_t u;
    uint16_t value;
} ble_uuid16_t;

#define BLE_UUID16_INIT(uuid16) { .u = { .type = 16 }, .value = (uuid16) }
#define BLE_UUID16_DECLARE(uuid16) ((ble_uuid_t *)(&(ble_uuid16_t)BLE_UUID16_INIT(uuid16)))

typedef struct {
    uint8_t type;
    uint8_t val[6];
} ble_addr_t;
