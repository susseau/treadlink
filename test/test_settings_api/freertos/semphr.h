#pragma once

// Native stand-in for FreeRTOS mutexes: tests run on one thread, so locking is a no-op
typedef void *SemaphoreHandle_t;

static int s_stub_mutex;

static inline SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    return &s_stub_mutex;
}

static inline int xSemaphoreTake(SemaphoreHandle_t mutex, unsigned ticks)
{
    (void)mutex;
    (void)ticks;
    return 1;
}

static inline int xSemaphoreGive(SemaphoreHandle_t mutex)
{
    (void)mutex;
    return 1;
}
