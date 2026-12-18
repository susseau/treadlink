#pragma once

#include <stddef.h>
#include "esp_err.h"

// Native stand-in for nvs.h; implemented by the in-memory store in test_main.c
#define ESP_ERR_NVS_NOT_FOUND 0x1102

typedef unsigned nvs_handle_t;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *handle);
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *buf, size_t *len);
esp_err_t nvs_get_str(nvs_handle_t handle, const char *key, char *buf, size_t *len);
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *buf, size_t len);
esp_err_t nvs_set_str(nvs_handle_t handle, const char *key, const char *value);
esp_err_t nvs_commit(nvs_handle_t handle);
void nvs_close(nvs_handle_t handle);
