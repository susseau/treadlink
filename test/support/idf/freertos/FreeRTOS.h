#pragma once

#include <stdint.h>

// Native stand-in for FreeRTOS.h: one tick is one millisecond
typedef uint32_t TickType_t;

#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
