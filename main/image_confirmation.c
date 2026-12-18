#include "image_confirmation.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "event_log.h"
#include "settings.h"
#include "wifi_manager.h"

static const char *TAG = "image_confirm";

// A new OTA image stays pending until it proves it works; a reset before that rolls it back
#define IMAGE_TRIAL_RUN_MS 30000          // a crash shortly after boot still rolls back
#define IMAGE_NETWORK_DEADLINE_MS 120000  // an image that cannot reach the network is dropped
#define IMAGE_CHECK_INTERVAL_MS 1000

static bool is_image_pending(void)
{
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK
        && state == ESP_OTA_IMG_PENDING_VERIFY;
}

// The next update arrives over the network: in STA mode that needs an IP from the router,
// in AP mode the device is the network
static bool is_network_ready(void)
{
    return settings_get().wifi_mode == 0 || wifi_manager_is_connected();
}

static void confirm_image_task(void *arg)
{
    for (int waited_ms = 0; ; waited_ms += IMAGE_CHECK_INTERVAL_MS) {
        vTaskDelay(pdMS_TO_TICKS(IMAGE_CHECK_INTERVAL_MS));
        if (waited_ms >= IMAGE_TRIAL_RUN_MS && is_network_ready()) {
            break;
        }
        if (waited_ms >= IMAGE_NETWORK_DEADLINE_MS) {
            ESP_LOGE(TAG, "No network with the new firmware, rolling back");
            esp_ota_mark_app_invalid_rollback_and_reboot();
        }
    }
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Firmware confirmation failed: %s", esp_err_to_name(err));
    } else {
        event_log('I', "Firmware confirmed");
    }
    vTaskDelete(NULL);
}

void image_confirmation_start(void)
{
    if (is_image_pending()) {
        xTaskCreate(confirm_image_task, "confirm_image", 3072, NULL, 1, NULL);
    }
}
