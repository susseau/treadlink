#pragma once

#include "config_model.h"
#include "esp_err.h"
#include <stdbool.h>

// Initializes NVS and loads the stored settings into RAM
esp_err_t settings_init(void);
// Copy of the settings held in RAM; never touches flash
treadlink_config_t settings_get(void);
// OTA is on only when a token is stored
bool settings_ota_enabled(void);
// Constant-time comparison; the token never leaves this module
bool settings_ota_token_matches(const char *given);
