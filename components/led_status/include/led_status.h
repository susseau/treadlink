#pragma once

#include "esp_err.h"
#include "led_state.h"

esp_err_t led_status_init(void);
void led_status_set(led_state_t state);
