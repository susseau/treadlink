#include "ble_ftms_client.h"
#include "ftms_client_internal.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "ftms_client";

static volatile ftms_state_t s_state = FTMS_STATE_IDLE;
static ftms_state_cb_t s_state_cb;
// Holds each state write together with its report: changes come from the NimBLE host,
// ftms_recon and HTTP tasks, and a report overtaken by a newer one would leave the listener
// with a stale state
static StaticSemaphore_t s_state_lock_buf;
static SemaphoreHandle_t s_state_lock;

void ftms_state_init(void)
{
    s_state_lock = xSemaphoreCreateMutexStatic(&s_state_lock_buf);
}

void ftms_client_set_state_cb(ftms_state_cb_t cb)
{
    s_state_cb = cb;
}

void ftms_client_set_state(ftms_state_t new_state)
{
    xSemaphoreTake(s_state_lock, portMAX_DELAY);
    if (s_state != new_state) {
        ESP_LOGI(TAG, "State: %d -> %d", s_state, new_state);
        s_state = new_state;
        if (s_state_cb) {
            s_state_cb(new_state);
        }
    }
    xSemaphoreGive(s_state_lock);
}

void ftms_client_resend_state(void)
{
    xSemaphoreTake(s_state_lock, portMAX_DELAY);
    if (s_state_cb) {
        s_state_cb(s_state);
    }
    xSemaphoreGive(s_state_lock);
}

bool ftms_client_is_connected(void)
{
    return s_state >= FTMS_STATE_DISCOVERING && s_state <= FTMS_STATE_STREAMING;
}

ftms_state_t ftms_client_get_state(void)
{
    return s_state;
}
