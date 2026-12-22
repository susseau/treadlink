#pragma once

#include <stdbool.h>

#include "ftms_cp.h"
#include "led_state.h"
#include "treadmill_telemetry.h"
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
    ftms_cp_status_t control;
    telemetry_sample_t sample;
} device_status_t;

// Measurements read as zero unless the treadmill is connected
device_status_t device_status_visible(device_status_t status);
led_state_t device_status_led(const device_status_t *status);
