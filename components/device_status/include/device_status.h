#pragma once

#include <stdbool.h>

#include "led_state.h"
#include "wifi_policy.h"

// Device state for the panel and the LED, and the rules that read it.
// No ESP-IDF dependency; device_status_reader.h collects the state.

typedef enum {
    TREADMILL_LINK_DOWN = 0,
    TREADMILL_LINK_SCANNING,
    TREADMILL_LINK_LISTENING,  // waiting for the saved treadmill to advertise
    TREADMILL_LINK_CONNECTED,
} treadmill_link_t;

typedef struct {
    treadmill_link_t treadmill;
    bool garmin_connected;
    wifi_state_t wifi;
} device_status_t;

led_state_t device_status_led(const device_status_t *status);
