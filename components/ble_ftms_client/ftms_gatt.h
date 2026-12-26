#pragma once

#include "ble_ftms_client.h"
#include "host/ble_gap.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// GATT side of the treadmill link: discovery, subscriptions and raw Control Point
// writes and indications; the Control Point protocol itself lives in ftms_cp
void ftms_gatt_init(ftms_data_cb_t data_cb);
// Raises the MTU, then discovers FTMS and subscribes to Treadmill Data on a new connection
void ftms_gatt_start(uint16_t conn_handle);
// Forgets handles after the link is lost
void ftms_gatt_reset(void);
void ftms_gatt_on_notify_rx(const struct ble_gap_event *event);

typedef struct {
    // Control Point indications are on; Supported Speed Range is missing or unreadable
    void (*on_ready)(void);
    // Control Point indications are on; raw Supported Speed Range value
    void (*on_speed_range)(const uint8_t *data, size_t len);
    void (*on_missing)(void); // no Control Point or its CCCD
    void (*on_indication)(const uint8_t *data, size_t len);
    void (*on_write_done)(bool ok);
} ftms_gatt_cp_events_t;

// Called by ftms_cmd_init, before ftms_client_init;
// events run in the NimBLE host task
void ftms_gatt_set_cp_events(const ftms_gatt_cp_events_t *events);
// Starts one Control Point write; false without a link,
// without Control Point or when NimBLE refuses
bool ftms_gatt_cp_write(const uint8_t *bytes, size_t len);
