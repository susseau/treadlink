#pragma once

#include "freertos/FreeRTOS.h"
#include <stddef.h>

// Native stand-in for FreeRTOS software timers: they never fire
typedef struct timer_stub *TimerHandle_t;
typedef void (*TimerCallbackFunction_t)(TimerHandle_t timer);

static inline TimerHandle_t xTimerCreate(const char *name, TickType_t period, BaseType_t auto_reload,
                                         void *timer_id, TimerCallbackFunction_t callback)
{
    (void)name;
    (void)period;
    (void)auto_reload;
    (void)timer_id;
    (void)callback;
    return NULL;
}

static inline BaseType_t xTimerStart(TimerHandle_t timer, TickType_t ticks_to_wait)
{
    (void)timer;
    (void)ticks_to_wait;
    return pdTRUE;
}

static inline BaseType_t xTimerStop(TimerHandle_t timer, TickType_t ticks_to_wait)
{
    (void)timer;
    (void)ticks_to_wait;
    return pdTRUE;
}

static inline BaseType_t xTimerChangePeriod(TimerHandle_t timer, TickType_t period,
                                            TickType_t ticks_to_wait)
{
    (void)timer;
    (void)period;
    (void)ticks_to_wait;
    return pdTRUE;
}
