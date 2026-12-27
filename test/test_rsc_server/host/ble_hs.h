#pragma once

#include <stdbool.h>
#include <stdint.h>

// Native stand-in for the NimBLE host API used by ble_rsc_server.c: the values of the real
// headers, the functions are fakes of test_main.c. The other NimBLE headers include this one.
#define BLE_HS_FOREVER INT32_MAX
#define BLE_HS_EALREADY 2
#define BLE_HS_ENOMEM 6
#define BLE_HS_ADV_F_DISC_GEN 0x02
#define BLE_HS_ADV_F_BREDR_UNSUP 0x04
#define BLE_OWN_ADDR_PUBLIC 0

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

struct os_mbuf {
    uint16_t len;
};

struct ble_hs_adv_fields {
    uint8_t flags;
    const ble_uuid16_t *uuids16;
    uint8_t num_uuids16;
    unsigned uuids16_is_complete : 1;
    const uint8_t *name;
    uint8_t name_len;
    unsigned name_is_complete : 1;
    uint16_t appearance;
    unsigned appearance_is_present : 1;
};

uint16_t ble_uuid_u16(const ble_uuid_t *uuid);
int os_mbuf_append(struct os_mbuf *om, const void *data, uint16_t len);
struct os_mbuf *ble_hs_mbuf_from_flat(const void *buf, uint16_t len);
