#pragma once

#include "freertos/FreeRTOS.h"

// Native stand-in for FreeRTOS software timers, fakes of fakes_rtos.c: they never fire
typedef struct timer_stub *TimerHandle_t;
typedef void (*TimerCallbackFunction_t)(TimerHandle_t timer);

TimerHandle_t xTimerCreate(const char *name, TickType_t period, BaseType_t auto_reload,
                           void *timer_id, TimerCallbackFunction_t callback);
BaseType_t xTimerStart(TimerHandle_t timer, TickType_t ticks_to_wait);
