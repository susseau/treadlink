#include "rsc_measurement.h"

#define FLAG_TOTAL_DISTANCE_PRESENT 0x02
#define FLAG_RUNNING 0x04

static uint8_t halve_rounding_up(uint8_t value);

size_t rsc_measurement_encode(const rsc_data_t *data, uint8_t out[RSC_MEASUREMENT_MAX_LEN])
{
    size_t offset = 0;

    uint8_t flags = FLAG_TOTAL_DISTANCE_PRESENT;
    if (data->is_running) flags |= FLAG_RUNNING;
    out[offset++] = flags;

    out[offset++] = data->speed_256ths_mps & 0xFF;
    out[offset++] = (data->speed_256ths_mps >> 8) & 0xFF;

    // Garmin watches double the received cadence, although RSC defines it as steps per minute
    out[offset++] = halve_rounding_up(data->cadence_spm);

    out[offset++] = data->total_distance_dm & 0xFF;
    out[offset++] = (data->total_distance_dm >> 8) & 0xFF;
    out[offset++] = (data->total_distance_dm >> 16) & 0xFF;
    out[offset++] = (data->total_distance_dm >> 24) & 0xFF;

    return offset;
}

static uint8_t halve_rounding_up(uint8_t value)
{
    return value / 2 + value % 2;
}
