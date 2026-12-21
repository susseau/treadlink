#pragma once

#include "freertos/FreeRTOS.h"
#include <stddef.h>

// Native stand-in for FreeRTOS tasks: a created task never runs
typedef struct task_stub *TaskHandle_t;
typedef void (*TaskFunction_t)(void *arg);

static inline BaseType_t xTaskCreate(TaskFunction_t task, const char *name, uint32_t stack_depth,
                                     void *arg, UBaseType_t priority, TaskHandle_t *created_task)
{
    (void)task;
    (void)name;
    (void)stack_depth;
    (void)arg;
    (void)priority;
    *created_task = NULL;
    return pdTRUE;
}

static inline BaseType_t xTaskNotifyGive(TaskHandle_t task)
{
    (void)task;
    return pdTRUE;
}

static inline uint32_t ulTaskNotifyTake(BaseType_t clear_on_exit, TickType_t ticks_to_wait)
{
    (void)clear_on_exit;
    (void)ticks_to_wait;
    return 0;
}
