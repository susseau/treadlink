#pragma once

#include "config_model.h"
#include "esp_err.h"

esp_err_t config_store_init(void);
esp_err_t config_store_load(treadlink_config_t *config);
esp_err_t config_store_save(const treadlink_config_t *config);
void config_store_defaults(treadlink_config_t *config);
