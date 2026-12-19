#include "wifi_policy.h"

void wifi_policy_start(wifi_policy_t *policy, uint32_t now_ms)
{
    policy->has_ip = false;
    policy->ap_fallback = false;
    policy->no_ip_since_ms = now_ms;
}

void wifi_policy_lost_ip(wifi_policy_t *policy, uint32_t now_ms)
{
    if (!policy->has_ip) {
        return;
    }
    policy->has_ip = false;
    policy->no_ip_since_ms = now_ms;
}

wifi_policy_action_t wifi_policy_got_ip(wifi_policy_t *policy)
{
    bool had_fallback = policy->ap_fallback;
    policy->has_ip = true;
    policy->ap_fallback = false;
    return had_fallback ? WIFI_POLICY_STOP_AP : WIFI_POLICY_KEEP;
}

wifi_policy_action_t wifi_policy_tick(wifi_policy_t *policy, uint32_t now_ms)
{
    if (policy->has_ip || policy->ap_fallback) {
        return WIFI_POLICY_KEEP;
    }
    // Unsigned difference stays correct when the ms clock wraps
    if (now_ms - policy->no_ip_since_ms < WIFI_POLICY_FALLBACK_AFTER_MS) {
        return WIFI_POLICY_KEEP;
    }
    policy->ap_fallback = true;
    return WIFI_POLICY_START_AP;
}

uint32_t wifi_policy_retry_delay_ms(const wifi_policy_t *policy)
{
    return policy->ap_fallback ? WIFI_POLICY_FALLBACK_RETRY_MS : 0u;
}

bool wifi_policy_ap_fallback(const wifi_policy_t *policy)
{
    return policy->ap_fallback;
}

wifi_state_t wifi_state_select(bool ap_mode, bool ap_fallback, bool sta_connected)
{
    if (ap_fallback) {
        return WIFI_STATE_AP_FALLBACK;
    }
    if (ap_mode) {
        return WIFI_STATE_AP;
    }
    return sta_connected ? WIFI_STATE_CONNECTED : WIFI_STATE_CONNECTING;
}

const char *wifi_state_name(wifi_state_t state)
{
    switch (state) {
    case WIFI_STATE_CONNECTING: return "connecting";
    case WIFI_STATE_CONNECTED: return "connected";
    case WIFI_STATE_AP_FALLBACK: return "ap_fallback";
    case WIFI_STATE_AP:
    default: return "ap";
    }
}
