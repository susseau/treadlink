#pragma once

#include <stdint.h>
#include <stdbool.h>

// Clamp to [floor_kmh, max_kmh]; floor_kmh may sit below speed_min_kmh
// after the user slowed down on the console.
float speed_limits_clamp_kmh(float requested_kmh, float floor_kmh, float max_kmh);
// km/h -> 0.01 treadmill units (mph when treadmill_uses_mph), rounded to nearest;
// negative input gives 0. The only km/h -> treadmill unit conversion in firmware.
uint16_t speed_limits_to_treadmill_units(float speed_kmh, bool treadmill_uses_mph);
