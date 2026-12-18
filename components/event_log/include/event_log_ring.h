#pragma once

#include <stddef.h>
#include <stdint.h>

// Event log ring: the last EVENT_LOG_CAPACITY entries with ids rising from 1.
// No FreeRTOS or ESP-IDF dependency; the caller serialises access.

#define EVENT_LOG_CAPACITY 50
#define EVENT_LOG_TEXT_MAX 128

typedef struct {
    uint32_t id;
    char level;                      // 'I', 'W', 'E'
    char text[EVENT_LOG_TEXT_MAX];   // NUL-terminated
} event_log_entry_t;

// Zero-initialised ring is empty and ready: no init function
typedef struct {
    event_log_entry_t entries[EVENT_LOG_CAPACITY];
    uint32_t written;
} event_log_ring_t;

void event_log_ring_append(event_log_ring_t *ring, char level,
                           const char *text);
// Copies entries with id > after_id into out, oldest first, at most max;
// returns the number copied.
size_t event_log_ring_snapshot(const event_log_ring_t *ring,
                               uint32_t after_id,
                               event_log_entry_t *out, size_t max);
