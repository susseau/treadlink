#pragma once

// Native stand-in for ESP-IDF esp_err.h: only what ftms_gatt.c and ftms_cmd.c use
typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_STATE 0x103
