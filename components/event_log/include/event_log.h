#pragma once

#include "event_log_ring.h"
#include <stddef.h>
#include <stdint.h>

// Device event log for the panel; safe to call from any task, before any init
void event_log(char level, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
// Adapter for io.log callbacks of cmd_queue and workout (ctx unused)
void event_log_text(char level, const char *text, void *ctx);
// Copies entries with id > after_id into out, oldest first, at most max;
// returns the number copied.
size_t event_log_snapshot(uint32_t after_id, event_log_entry_t *out, size_t max);
uint32_t event_log_now_ms(void);
