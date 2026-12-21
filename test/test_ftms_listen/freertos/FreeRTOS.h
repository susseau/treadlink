#pragma once

#include <stdint.h>

// Native stand-in for ESP-IDF FreeRTOS: only what the ble_ftms_client files under test use
typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef unsigned TickType_t;

#define pdFALSE 0
#define pdTRUE 1
#define portMAX_DELAY ((TickType_t)~0u)
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))

// One thread: a critical section has nothing to keep out
typedef struct {
    int unused;
} portMUX_TYPE;

#define portMUX_INITIALIZER_UNLOCKED { 0 }
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux) ((void)(mux))
