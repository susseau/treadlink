#pragma once

#include <stdint.h>

// One log sink for the components below main, so they need no setter each
typedef void (*app_log_sink_t)(char level, const char *fmt, ...);

// Set once at boot; until then app_log drops entries
void app_log_set_sink(app_log_sink_t sink);
void app_log(char level, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
// Adapter for io.log callbacks of cmd_queue and workout (ctx unused)
void app_log_text(char level, const char *text, void *ctx);
uint32_t app_log_now_ms(void);
