#pragma once

#include "freertos/FreeRTOS.h"

// Native stand-in for a FreeRTOS mutex: one thread, so it only records whether it is held
typedef struct {
    int held;
} StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;

static inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *buffer)
{
    buffer->held = 0;
    return buffer;
}

static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks)
{
    (void)ticks;
    mutex->held++;
    return pdTRUE;
}

static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex)
{
    mutex->held--;
    return pdTRUE;
}
