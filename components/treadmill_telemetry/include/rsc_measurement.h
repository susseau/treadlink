#pragma once

#include <stddef.h>
#include <stdint.h>
#include "treadmill_telemetry.h"

#define RSC_MEASUREMENT_MAX_LEN 8

// RSC Measurement (0x2A53): flags, speed, half of the cadence, total distance; returns bytes written
size_t rsc_measurement_encode(const rsc_data_t *data, uint8_t out[RSC_MEASUREMENT_MAX_LEN]);
