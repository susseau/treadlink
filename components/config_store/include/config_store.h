#pragma once

#include "config_model.h"
#include "esp_err.h"
#include <stddef.h>

esp_err_t config_store_init(void);
esp_err_t config_store_load(treadlink_config_t *config);
esp_err_t config_store_save(const treadlink_config_t *config);
void config_store_defaults(treadlink_config_t *config);
// Empty string when no token is saved or NVS cannot be read: OTA stays disabled
void config_store_load_ota_token(char *token, size_t size);
esp_err_t config_store_save_ota_token(const char *token);
