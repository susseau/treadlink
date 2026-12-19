#pragma once

// Native stand-in for ESP-IDF FreeRTOS: only what ftms_state.c uses
typedef int BaseType_t;
typedef unsigned TickType_t;

#define pdTRUE 1
#define portMAX_DELAY ((TickType_t)~0u)
