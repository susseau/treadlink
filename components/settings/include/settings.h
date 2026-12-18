#pragma once

#include "config_model.h"
#include "esp_err.h"

// Initializes NVS and loads the stored settings into RAM
esp_err_t settings_init(void);
// Copy of the settings held in RAM; never touches flash
treadlink_config_t settings_get(void);
