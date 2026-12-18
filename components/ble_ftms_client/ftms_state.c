#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "esp_log.h"

static const char *TAG = "ftms_client";

static volatile ftms_state_t s_state = FTMS_STATE_IDLE;

void ftms_client_set_state(ftms_state_t new_state)
{
    if (s_state != new_state) {
        ESP_LOGI(TAG, "State: %d -> %d", s_state, new_state);
        s_state = new_state;
    }
}

bool ftms_client_is_connected(void)
{
    return s_state >= FTMS_STATE_DISCOVERING && s_state <= FTMS_STATE_STREAMING;
}

ftms_state_t ftms_client_get_state(void)
{
    return s_state;
}
