#pragma once

#include <stdint.h>

// Native stand-in for NimBLE host/ble_hs.h: the values of the real header, the functions
// are fakes of fakes_gatt.c
#define BLE_HS_ENOTCONN 7
#define BLE_HS_EDONE 14
#define BLE_HS_EBUSY 15

#define BLE_UUID_TYPE_16 16

typedef struct {
    uint8_t type;
} ble_uuid_t;

typedef struct {
    ble_uuid_t u;
    uint16_t value;
} ble_uuid16_t;

typedef union {
    ble_uuid_t u;
    ble_uuid16_t u16;
} ble_uuid_any_t;

#define BLE_UUID16_INIT(uuid16) { .u = { .type = BLE_UUID_TYPE_16 }, .value = (uuid16) }

int ble_uuid_cmp(const ble_uuid_t *uuid1, const ble_uuid_t *uuid2);
uint16_t ble_uuid_u16(const ble_uuid_t *uuid);

// One flat buffer instead of the mbuf chain
struct os_mbuf {
    const uint8_t *data;
    uint16_t len;
};

#define OS_MBUF_PKTLEN(om) ((om)->len)

int ble_hs_mbuf_to_flat(const struct os_mbuf *om, void *flat, uint16_t max_len, uint16_t *out_copy_len);
