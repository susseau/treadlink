#pragma once

#include <stdint.h>

// One log sink for the components below main, so they need no setter each
typedef void (*event_log_sink_t)(char level, const char *fmt, ...);

// Set once at boot; until then event_log drops entries
void event_log_set_sink(event_log_sink_t sink);
void event_log(char level, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
// Adapter for io.log callbacks of cmd_queue and workout (ctx unused)
void event_log_text(char level, const char *text, void *ctx);
uint32_t event_log_now_ms(void);
