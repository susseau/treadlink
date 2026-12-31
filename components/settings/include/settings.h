#pragma once

#include "config_model.h"
#include "settings_core.h"
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>

// Initializes NVS and loads the stored settings into RAM
esp_err_t settings_init(void);
// Copy of the settings held in RAM; never touches flash
treadlink_config_t settings_get(void);
// OTA is on only when a token is stored
bool settings_ota_enabled(void);
// Constant-time comparison; the token never leaves this module
bool settings_ota_token_matches(const char *given);

// Called with a copy of the new config after every applied change; ESP_ERR_NO_MEM when all slots are taken
esp_err_t settings_on_change(settings_change_cb_t cb);
// Validates, saves and loads the update into RAM, then notifies the subscribers outside the lock
settings_result_t settings_apply(const settings_update_t *update, bool workout_active);
// Saves the treadmill chosen in the panel; notifies the subscribers on SETTINGS_OK
settings_status_t settings_save_treadmill(const settings_treadmill_t *treadmill);
// Saves the address of the Garmin service ("" clears it); no subscriber is notified, because
// only the pages use the address
settings_status_t settings_save_garmin_url(const char *url);
// Copies the saved address into out, "" when there is none; GARMIN_URL_MAX_LEN + 1 bytes always fit it
void settings_garmin_url(char *out, size_t size);
