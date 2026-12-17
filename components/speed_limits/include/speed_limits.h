#pragma once

#include <stdint.h>
#include <stdbool.h>

// Clamp to [floor_kmh, max_kmh]; floor_kmh may sit below speed_min_kmh
// after the user slowed down on the console.
float speed_limits_clamp_kmh(float requested_kmh, float floor_kmh, float max_kmh);
