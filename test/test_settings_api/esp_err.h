#pragma once

// Native stand-in for ESP-IDF esp_err.h: only what settings.c uses
typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERROR_CHECK(x) ((void)(x))

static inline const char *esp_err_to_name(esp_err_t err)
{
    (void)err;
    return "esp_err";
}
