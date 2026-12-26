#pragma once

#include "freertos/FreeRTOS.h"

// Native stand-in for a FreeRTOS mutex, a fake of fakes_rtos.c: one thread, so taking a held
// mutex (a deadlock on the device) fails the test
typedef struct mutex_stub *SemaphoreHandle_t;

SemaphoreHandle_t xSemaphoreCreateMutex(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex);
