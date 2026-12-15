#include "speed_limits.h"

// Same factor as data_bridge uses for mph telemetry
#define MPH_TO_KMH 1.60934f

float speed_limits_clamp_kmh(float requested_kmh, float floor_kmh, float max_kmh)
{
    if (requested_kmh > max_kmh) return max_kmh;
    if (requested_kmh < floor_kmh) return floor_kmh;
    return requested_kmh;
}

uint16_t speed_limits_to_treadmill_units(float speed_kmh, bool treadmill_uses_mph)
{
    if (speed_kmh <= 0.0f) return 0;

    float speed = treadmill_uses_mph ? speed_kmh / MPH_TO_KMH : speed_kmh;
    return (uint16_t)(speed * 100.0f + 0.5f);
}
