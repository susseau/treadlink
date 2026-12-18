#pragma once

#include <stdbool.h>
#include <stdint.h>

// Delay between reconnect attempts: exponential backoff 5 s -> 60 s, then after
// 10 min of failed attempts one attempt every 5 min, without end.
// No ESP-IDF dependency; the caller passes time in ms.

#define RECONNECT_POLICY_INITIAL_MS   5000u
#define RECONNECT_POLICY_MAX_MS       60000u
#define RECONNECT_POLICY_SLOW_AFTER_MS 600000u  // 10 min of failed attempts
#define RECONNECT_POLICY_SLOW_MS      300000u   // 5 min

typedef struct {
    bool failing;
    uint32_t failing_since_ms;
    uint32_t next_delay_ms;
} reconnect_policy_t;

// Forget earlier failures: the next failure starts the backoff and the 10-min clock
void reconnect_policy_reset(reconnect_policy_t *policy);
// Delay before the next attempt after an attempt that failed at now_ms
uint32_t reconnect_policy_after_failure(reconnect_policy_t *policy, uint32_t now_ms);
