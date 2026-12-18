#include "event_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include <stdarg.h>
#include <stdio.h>

// Zero-initialised ring needs no init, so entries from early boot are kept
static event_log_ring_t s_ring;
// Spinlock, not a mutex: usable before the scheduler and from any task
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void event_log(char level, const char *fmt, ...)
{
    char text[EVENT_LOG_TEXT_MAX];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    portENTER_CRITICAL(&s_mux);
    event_log_ring_append(&s_ring, level, text);
    portEXIT_CRITICAL(&s_mux);
}

void event_log_text(char level, const char *text, void *ctx)
{
    event_log(level, "%s", text);
}

size_t event_log_snapshot(uint32_t after_id, event_log_entry_t *out, size_t max)
{
    portENTER_CRITICAL(&s_mux);
    size_t copied = event_log_ring_snapshot(&s_ring, after_id, out, max);
    portEXIT_CRITICAL(&s_mux);
    return copied;
}

uint32_t event_log_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}
