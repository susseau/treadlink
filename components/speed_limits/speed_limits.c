#include "speed_limits.h"

float speed_limits_clamp_kmh(float requested_kmh, float floor_kmh, float max_kmh)
{
    if (requested_kmh > max_kmh) return max_kmh;
    if (requested_kmh < floor_kmh) return floor_kmh;
    return requested_kmh;
}
