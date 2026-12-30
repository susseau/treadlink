#pragma once

#include "freertos/task.h"

// Native stand-in for FreeRTOS semphr.h: only what components/workout_service uses in tests
typedef void *SemaphoreHandle_t;

#define portMAX_DELAY ((TickType_t)UINT32_MAX)

SemaphoreHandle_t xSemaphoreCreateMutex(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex);
