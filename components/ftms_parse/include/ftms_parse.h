#pragma once

#include <stdint.h>
#include <stdbool.h>

// Input from FTMS treadmill (Treadmill Data characteristic 0x2ACD)
typedef struct {
    uint16_t speed_001kmh;     // 0.01 units: km/h, or mph when the treadmill reports mph
    int16_t  incline_01pct;
    uint32_t total_distance_m;
    uint8_t  hr_bpm;           // 0 = no heart rate
    uint16_t elapsed_s;
    bool     has_speed;        // false in a packet of a split record that carries no speed
    bool     has_incline;
    bool     has_distance;
    bool     has_hr;
    bool     has_elapsed;
} ftms_treadmill_data_t;

// Returns false (and zeroes *out) when the packet is too short for the flags
// or for the speed they announce; otherwise true with every field that fits
// in the packet.
bool ftms_parse_treadmill_data(const uint8_t *data, uint16_t len,
                               ftms_treadmill_data_t *out);

// Maximum of Supported Speed Range (0x2AD4) in treadmill speed units;
// false when len < 4
bool ftms_parse_speed_range_max(const uint8_t *data, uint16_t len, uint16_t *max_units);

// Descriptor search range of one characteristic as ble_gattc_disc_all_dscs
// arguments: descriptors lie in (start, end]. {0, 0}: not found;
// end == 0: still open; end == start: no descriptors.
typedef struct {
    uint16_t start; // the characteristic value handle
    uint16_t end;
} ftms_handle_range_t;

// Characteristics arrive in ascending handle order (ATT Read By Type), so
// the first declaration after an open range closes it just before itself
void ftms_dsc_range_on_decl(ftms_handle_range_t *range, uint16_t def_handle);
// Service end closes a range that is still open
void ftms_dsc_range_finish(ftms_handle_range_t *range, uint16_t svc_end);

typedef enum {
    FTMS_NOTIFY_TREADMILL_DATA,
    FTMS_NOTIFY_CONTROL_POINT,
    FTMS_NOTIFY_UNKNOWN,
} ftms_notify_route_t;

// Destination of a notification by its attribute handle. Handle 0 is never
// a known characteristic (both known handles are 0 before discovery and
// after reset), so it is always FTMS_NOTIFY_UNKNOWN.
ftms_notify_route_t ftms_notify_route(uint16_t handle,
                                      uint16_t treadmill_data_handle,
                                      uint16_t control_point_handle);
