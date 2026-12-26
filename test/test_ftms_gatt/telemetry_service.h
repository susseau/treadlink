#pragma once

#include <stdint.h>

// Native stand-in for telemetry_service.h: only the conversion ftms_cmd.c uses, a fake of fakes_rtos.c
uint16_t telemetry_service_to_treadmill_units(float speed_kmh);
