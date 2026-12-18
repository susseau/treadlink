#include "event_log_ring.h"
#include <stdio.h>

void event_log_ring_append(event_log_ring_t *ring, char level,
                           const char *text)
{
    uint32_t id = ++ring->written;
    event_log_entry_t *e = &ring->entries[(id - 1) % EVENT_LOG_CAPACITY];
    e->id = id;
    e->level = level;
    snprintf(e->text, sizeof(e->text), "%s", text);
}

size_t event_log_ring_snapshot(const event_log_ring_t *ring,
                               uint32_t after_id,
                               event_log_entry_t *out, size_t max)
{
    size_t copied = 0;
    uint32_t oldest = ring->written > EVENT_LOG_CAPACITY ? ring->written - EVENT_LOG_CAPACITY : 0;
    for (uint32_t i = oldest; i < ring->written && copied < max; i++) {
        const event_log_entry_t *e = &ring->entries[i % EVENT_LOG_CAPACITY];
        if (e->id <= after_id) {
            continue;
        }
        out[copied++] = *e;
    }
    return copied;
}
