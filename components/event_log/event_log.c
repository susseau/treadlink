#include "event_log.h"
#include "esp_timer.h"
#include <stdarg.h>
#include <stdio.h>

#define LOG_MAX_LEN 128

static event_log_sink_t s_sink;

void event_log_set_sink(event_log_sink_t sink)
{
    s_sink = sink;
}

void event_log(char level, const char *fmt, ...)
{
    if (s_sink == NULL) return;
    char text[LOG_MAX_LEN];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    s_sink(level, "%s", text);
}

void event_log_text(char level, const char *text, void *ctx)
{
    event_log(level, "%s", text);
}

uint32_t event_log_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}
