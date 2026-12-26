// FreeRTOS, clock, event log and telemetry fakes under ftms_cmd.c
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <unity.h>

#include "fakes.h"
#include "event_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "telemetry_service.h"

uint32_t s_now_ms;
char s_log_texts[MAX_RECORDED][LOG_TEXT_SIZE];
int s_log_count;

// --- FreeRTOS fakes ---

static struct mutex_stub {
    bool held;
} s_mutex;
static struct task_stub {
    TaskFunction_t run;
} s_tick_task;
static struct timer_stub {
    int unused;
} s_timer;
static jmp_buf s_tick_pass_done;
static int s_notify_takes;

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    s_mutex.held = false;
    return &s_mutex;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks)
{
    (void)ticks;
    TEST_ASSERT_FALSE_MESSAGE(mutex->held, "mutex taken while held");
    mutex->held = true;
    return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex)
{
    mutex->held = false;
    return pdTRUE;
}

bool mutex_is_held(void)
{
    return s_mutex.held;
}

BaseType_t xTaskCreate(TaskFunction_t task, const char *name, uint32_t stack_depth, void *arg,
                       UBaseType_t priority, TaskHandle_t *created_task)
{
    (void)name;
    (void)stack_depth;
    (void)arg;
    (void)priority;
    s_tick_task.run = task;
    *created_task = &s_tick_task;
    return pdPASS;
}

BaseType_t xTaskNotifyGive(TaskHandle_t task)
{
    (void)task;
    return pdTRUE;
}

// The task loop waits here: the first wait of a pass returns, the second ends the pass
uint32_t ulTaskNotifyTake(BaseType_t clear_on_exit, TickType_t ticks_to_wait)
{
    (void)clear_on_exit;
    (void)ticks_to_wait;
    if (s_notify_takes++ > 0) {
        longjmp(s_tick_pass_done, 1);
    }
    return 1;
}

void run_tick(void)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(s_tick_task.run, "tick task not created");
    s_notify_takes = 0;
    if (setjmp(s_tick_pass_done) == 0) {
        s_tick_task.run(NULL);
    }
}

TimerHandle_t xTimerCreate(const char *name, TickType_t period, BaseType_t auto_reload,
                           void *timer_id, TimerCallbackFunction_t callback)
{
    (void)name;
    (void)period;
    (void)auto_reload;
    (void)timer_id;
    (void)callback;
    return &s_timer;
}

BaseType_t xTimerStart(TimerHandle_t timer, TickType_t ticks_to_wait)
{
    (void)timer;
    (void)ticks_to_wait;
    return pdTRUE;
}

// --- Clock, event log and telemetry fakes ---

uint32_t event_log_now_ms(void)
{
    return s_now_ms;
}

void event_log_text(char level, const char *text, void *ctx)
{
    (void)level;
    (void)ctx;
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(MAX_RECORDED, s_log_count, "too many log entries");
    snprintf(s_log_texts[s_log_count++], LOG_TEXT_SIZE, "%s", text);
}

void event_log(char level, const char *fmt, ...)
{
    char text[LOG_TEXT_SIZE];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    event_log_text(level, text, NULL);
}

uint16_t telemetry_service_to_treadmill_units(float speed_kmh)
{
    return (uint16_t)(speed_kmh * 100.0f + 0.5f);
}

void fakes_reset(void)
{
    fakes_gatt_reset();
    s_now_ms = 0;
    s_log_count = 0;
    s_tick_task.run = NULL;
}
