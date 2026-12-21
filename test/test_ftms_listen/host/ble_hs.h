#pragma once

#include <stdint.h>

// Native stand-in for NimBLE host/ble_hs.h: the values of the real header
#define BLE_HS_FOREVER INT32_MAX

#define BLE_HS_EALREADY 2
#define BLE_HS_ENOTCONN 7
#define BLE_HS_EAPP 9
#define BLE_HS_ETIMEOUT 13
#define BLE_HS_EBUSY 15

#define BLE_OWN_ADDR_PUBLIC 0x00
#define BLE_ERR_REM_USER_CONN_TERM 0x13
#define BLE_HCI_CONN_FILT_NO_WL 0

typedef struct {
    uint8_t type;
    uint8_t val[6];
} ble_addr_t;

typedef struct {
    uint8_t type;
} ble_uuid_t;

typedef struct {
    ble_uuid_t u;
    uint16_t value;
} ble_uuid16_t;

// Only the advertisement fields the scan reads
struct ble_hs_adv_fields {
    const ble_uuid16_t *uuids16;
    uint8_t num_uuids16;
    const uint8_t *name;
    uint8_t name_len;
};

// Fakes of scan_unit.c
int ble_hs_adv_parse_fields(struct ble_hs_adv_fields *adv_fields, const uint8_t *src, uint8_t src_len);
uint16_t ble_uuid_u16(const ble_uuid_t *uuid);
