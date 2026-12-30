#pragma once

#include "freertos/FreeRTOS.h"

// Native stand-in for FreeRTOS task.h: only what components/web_server and
// components/workout_service use in tests
typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef void *TaskHandle_t;
typedef void (*TaskFunction_t)(void *arg);

#define pdTRUE ((BaseType_t)1)
#define pdPASS pdTRUE

void vTaskDelay(TickType_t ticks);
BaseType_t xTaskCreate(TaskFunction_t task, const char *name, uint32_t stack_depth, void *arg,
                       UBaseType_t priority, TaskHandle_t *created_task);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
