#pragma once

#include <stdint.h>

// Native stand-in for ESP-IDF FreeRTOS: only what ftms_cmd.c uses
typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef unsigned TickType_t;

#define pdFALSE 0
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY ((TickType_t)~0u)
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
