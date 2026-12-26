#include "device_status.h"

device_status_t device_status_visible(device_status_t status)
{
    if (status.treadmill != TREADMILL_LINK_CONNECTED) {
        status.sample = (telemetry_sample_t){0};
    } else if (status.sample.belt_stopped) {
        status.sample.speed_kmh = 0.0f;
        status.sample.rsc.cadence_spm = 0;
    }
    return status;
}

led_state_t device_status_led(const device_status_t *status)
{
    if (status->treadmill == TREADMILL_LINK_CONNECTED) {
        return status->garmin_connected ? LED_STATE_BOTH_CONNECTED : LED_STATE_TREADMILL_ONLY;
    }
    if (status->treadmill == TREADMILL_LINK_SCANNING ||
        status->treadmill == TREADMILL_LINK_LISTENING) {
        return LED_STATE_SCANNING;
    }
    if (!status->garmin_connected && status->wifi == WIFI_STATE_AP_FALLBACK) {
        return LED_STATE_WIFI_AP;
    }
    return LED_STATE_NO_CONNECTION;
}
