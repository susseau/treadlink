#pragma once

// Native stand-in for ESP-IDF esp_err.h: only what workout_api.c uses
typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
