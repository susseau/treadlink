#pragma once

#include <stdbool.h>
#include <stdint.h>

// When to start and stop the fallback AP next to STA, and how often STA retries
// while the fallback AP is on.
// No ESP-IDF dependency; the caller passes time in ms.

#define WIFI_POLICY_FALLBACK_AFTER_MS 30000u  // STA without IP this long -> fallback AP
#define WIFI_POLICY_FALLBACK_RETRY_MS 60000u  // STA retry period while the fallback AP is on

typedef enum {
    WIFI_POLICY_KEEP = 0,
    WIFI_POLICY_START_AP,
    WIFI_POLICY_STOP_AP,
} wifi_policy_action_t;

typedef struct {
    bool has_ip;
    bool ap_fallback;
    uint32_t no_ip_since_ms;
} wifi_policy_t;

// STA started and has no IP yet; the 30 s clock starts at now_ms, no fallback AP
void wifi_policy_start(wifi_policy_t *policy, uint32_t now_ms);
// STA lost its IP or an attempt failed; keeps the clock when STA had no IP already
void wifi_policy_lost_ip(wifi_policy_t *policy, uint32_t now_ms);
// STA got an IP; STOP_AP when the fallback AP was on, otherwise KEEP
wifi_policy_action_t wifi_policy_got_ip(wifi_policy_t *policy);
// Periodic check; START_AP once when STA has had no IP for 30 s
wifi_policy_action_t wifi_policy_tick(wifi_policy_t *policy, uint32_t now_ms);
// Delay before the next STA attempt after a failure: 0 without fallback, 60 s with it
uint32_t wifi_policy_retry_delay_ms(const wifi_policy_t *policy);
bool wifi_policy_ap_fallback(const wifi_policy_t *policy);

// What the panel shows about the network; one value, so no contradictory combination exists
typedef enum {
    WIFI_STATE_AP = 0,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_AP_FALLBACK,
} wifi_state_t;

// ap_fallback wins over ap_mode: a failed STA start sets both
wifi_state_t wifi_state_select(bool ap_mode, bool ap_fallback, bool sta_connected);
const char *wifi_state_name(wifi_state_t state);  // "ap", "connecting", "connected", "ap_fallback"; unknown -> "ap"
