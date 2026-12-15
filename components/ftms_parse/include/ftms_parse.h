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
    bool     has_incline;
    bool     has_distance;
    bool     has_hr;
    bool     has_elapsed;
} ftms_treadmill_data_t;

// Returns false (and zeroes *out) when len < 4; otherwise true with every
// field that fits in the packet.
bool ftms_parse_treadmill_data(const uint8_t *data, uint16_t len,
                               ftms_treadmill_data_t *out);
