#include "ftms_parse.h"
#include <string.h>

#define BIT_MORE_DATA       0
#define BIT_TOTAL_DISTANCE  2
#define BIT_INCLINATION     3
#define BIT_HEART_RATE      8
#define BIT_ELAPSED_TIME    10

// Byte length of each optional field by its flag bit (FTMS spec, 0x2ACD).
// Fields after Elapsed Time are never read, so the table stops there.
static const uint8_t FIELD_SIZE_BY_BIT[BIT_ELAPSED_TIME + 1] = {
    [1] = 2,  // Average Speed
    [2] = 3,  // Total Distance
    [3] = 4,  // Inclination + Ramp Angle
    [4] = 4,  // Elevation Gain
    [5] = 1,  // Instantaneous Pace
    [6] = 1,  // Average Pace
    [7] = 5,  // Expended Energy
    [8] = 1,  // Heart Rate
    [9] = 1,  // Metabolic Equivalent
    [10] = 2, // Elapsed Time
};

static void read_field(int bit, const uint8_t *field, ftms_treadmill_data_t *out);

bool ftms_parse_treadmill_data(const uint8_t *data, uint16_t len,
                               ftms_treadmill_data_t *out)
{
    memset(out, 0, sizeof(*out));
    if (len < 2) return false;

    uint16_t flags = data[0] | (data[1] << 8);
    uint16_t offset = 2;
    // Inverted flag: More Data = 1 means a split record, with the speed in another packet
    if (!(flags & (1 << BIT_MORE_DATA))) {
        if (len < 4) return false;
        out->speed_001kmh = data[2] | (data[3] << 8);
        out->has_speed = true;
        offset = 4;
    }

    for (int bit = 1; bit <= BIT_ELAPSED_TIME; bit++) {
        if (!(flags & (1 << bit))) continue;
        uint8_t size = FIELD_SIZE_BY_BIT[bit];
        // A field cut by the packet end is treated as absent, along with the rest
        if (offset + size > len) break;
        read_field(bit, &data[offset], out);
        offset += size;
    }
    return true;
}

static void read_field(int bit, const uint8_t *field, ftms_treadmill_data_t *out)
{
    switch (bit) {
    case BIT_TOTAL_DISTANCE:
        out->total_distance_m = field[0] | (field[1] << 8) | (field[2] << 16);
        out->has_distance = true;
        break;
    case BIT_INCLINATION:
        out->incline_01pct = (int16_t)(field[0] | (field[1] << 8));
        out->has_incline = true;
        break;
    case BIT_HEART_RATE:
        out->hr_bpm = field[0];
        out->has_hr = true;
        break;
    case BIT_ELAPSED_TIME:
        out->elapsed_s = field[0] | (field[1] << 8);
        out->has_elapsed = true;
        break;
    default:
        break;
    }
}

// Three uint16 little-endian fields: minimum, maximum, increment
bool ftms_parse_speed_range_max(const uint8_t *data, uint16_t len, uint16_t *max_units)
{
    if (len < 4) return false;
    *max_units = data[2] | (data[3] << 8);
    return true;
}

static bool dsc_range_is_open(const ftms_handle_range_t *range)
{
    return range->start != 0 && range->end == 0;
}

void ftms_dsc_range_on_decl(ftms_handle_range_t *range, uint16_t def_handle)
{
    if (!dsc_range_is_open(range) || def_handle <= range->start) {
        return;
    }
    range->end = def_handle - 1;
}

void ftms_dsc_range_finish(ftms_handle_range_t *range, uint16_t svc_end)
{
    if (!dsc_range_is_open(range)) {
        return;
    }
    range->end = svc_end;
}

ftms_notify_route_t ftms_notify_route(uint16_t handle,
                                      uint16_t treadmill_data_handle,
                                      uint16_t control_point_handle)
{
    if (handle == 0) {
        return FTMS_NOTIFY_UNKNOWN;
    }
    if (handle == treadmill_data_handle) {
        return FTMS_NOTIFY_TREADMILL_DATA;
    }
    if (handle == control_point_handle) {
        return FTMS_NOTIFY_CONTROL_POINT;
    }
    return FTMS_NOTIFY_UNKNOWN;
}
