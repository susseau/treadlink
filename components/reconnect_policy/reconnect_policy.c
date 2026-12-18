#include "reconnect_policy.h"

void reconnect_policy_reset(reconnect_policy_t *policy)
{
    policy->failing = false;
    policy->failing_since_ms = 0;
    policy->next_delay_ms = RECONNECT_POLICY_INITIAL_MS;
}

uint32_t reconnect_policy_after_failure(reconnect_policy_t *policy, uint32_t now_ms)
{
    if (!policy->failing) {
        policy->failing = true;
        policy->failing_since_ms = now_ms;
    }
    // Unsigned difference stays correct when the ms clock wraps
    if (now_ms - policy->failing_since_ms >= RECONNECT_POLICY_SLOW_AFTER_MS) {
        return RECONNECT_POLICY_SLOW_MS;
    }

    uint32_t delay_ms = policy->next_delay_ms;
    policy->next_delay_ms = delay_ms * 2 > RECONNECT_POLICY_MAX_MS ? RECONNECT_POLICY_MAX_MS : delay_ms * 2;
    return delay_ms;
}
