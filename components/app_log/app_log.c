#include "app_log.h"
#include "esp_timer.h"
#include <stdarg.h>
#include <stdio.h>

#define LOG_MAX_LEN 128

static app_log_sink_t s_sink;

void app_log_set_sink(app_log_sink_t sink)
{
    s_sink = sink;
}

void app_log(char level, const char *fmt, ...)
{
    if (s_sink == NULL) return;
    char text[LOG_MAX_LEN];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    s_sink(level, "%s", text);
}

void app_log_text(char level, const char *text, void *ctx)
{
    app_log(level, "%s", text);
}

uint32_t app_log_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}
