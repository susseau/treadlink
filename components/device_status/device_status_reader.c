#include "device_status_reader.h"

#include "ble_ftms_client.h"
#include "ble_rsc_server.h"
#include "ftms_cmd.h"
#include "telemetry_service.h"
#include "wifi_manager.h"

static treadmill_link_t treadmill_link_from(ftms_state_t state);

device_status_t device_status_read(void)
{
    device_status_t status = {
        .treadmill = treadmill_link_from(ftms_client_get_state()),
        .garmin_connected = rsc_server_is_connected(),
        .wifi = wifi_manager_state(),
        .control = ftms_cmd_control_status(),
    };
    // Read after the link state: the old sample is cleared before listening resumes, so a sample
    // taken once the new connection is visible cannot come from the previous one
    status.sample = telemetry_service_last_sample();
    return device_status_visible(status);
}

static treadmill_link_t treadmill_link_from(ftms_state_t state)
{
    switch (state) {
    case FTMS_STATE_SCANNING: return TREADMILL_LINK_SCANNING;
    case FTMS_STATE_RECONNECTING: return TREADMILL_LINK_LISTENING;
    case FTMS_STATE_DISCOVERING:
    case FTMS_STATE_SUBSCRIBING:
    case FTMS_STATE_STREAMING: return TREADMILL_LINK_CONNECTED;
    case FTMS_STATE_IDLE:
    default: return TREADMILL_LINK_DOWN;
    }
}
