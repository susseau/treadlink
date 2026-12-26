#pragma once

#include "freertos/FreeRTOS.h"

// Native stand-in for FreeRTOS tasks, fakes of fakes_rtos.c: the created task runs one pass of
// its loop per run_tick call
typedef struct task_stub *TaskHandle_t;
typedef void (*TaskFunction_t)(void *arg);

BaseType_t xTaskCreate(TaskFunction_t task, const char *name, uint32_t stack_depth, void *arg,
                       UBaseType_t priority, TaskHandle_t *created_task);
BaseType_t xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(BaseType_t clear_on_exit, TickType_t ticks_to_wait);
