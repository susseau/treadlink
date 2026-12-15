#include "ftms_parse.h"
#include <string.h>

#define FLAG_AVERAGE_SPEED   (1 << 1)
#define FLAG_TOTAL_DISTANCE  (1 << 2)
#define FLAG_INCLINATION     (1 << 3)

bool ftms_parse_treadmill_data(const uint8_t *data, uint16_t len,
                               ftms_treadmill_data_t *out)
{
    memset(out, 0, sizeof(*out));
    if (len < 4) return false;

    uint16_t offset = 0;

    uint16_t flags = data[offset] | (data[offset + 1] << 8);
    offset += 2;

    // Instantaneous Speed is ALWAYS present (0.01 km/h)
    out->speed_001kmh = data[offset] | (data[offset + 1] << 8);
    offset += 2;

    // Average Speed (bit 1)
    if (flags & FLAG_AVERAGE_SPEED) {
        if (offset + 2 > len) return false;
        offset += 2;
    }

    // Total Distance (bit 2) - 3 bytes uint24
    if (flags & FLAG_TOTAL_DISTANCE) {
        if (offset + 3 > len) return false;
        out->total_distance_m = data[offset] | (data[offset + 1] << 8) | (data[offset + 2] << 16);
        out->has_distance = true;
        offset += 3;
    }

    // Inclination + Ramp Angle (bit 3) - sint16 + sint16
    if (flags & FLAG_INCLINATION) {
        if (offset + 4 > len) return false;
        out->incline_01pct = (int16_t)(data[offset] | (data[offset + 1] << 8));
        out->has_incline = true;
        offset += 4;
    }

    return true;
}
