#pragma once

#include "config_model.h"
#include <stdbool.h>
#include <stddef.h>

#define SETTINGS_KEY_CONFIG "config"
#define SETTINGS_KEY_OTA_TOKEN "ota_token"
// Largest config blob read; a newer layout over this size gives defaults after a rollback
#define SETTINGS_BLOB_MAX 512

typedef enum { SETTINGS_IO_OK, SETTINGS_IO_NOT_FOUND, SETTINGS_IO_ERROR } settings_io_status_t;

// blob_get: copies the whole stored value into buf; *len = its size.
// A value longer than cap is SETTINGS_IO_ERROR. Token is a NUL-terminated string.
typedef struct {
    settings_io_status_t (*blob_get)(void *ctx, const char *key, void *buf, size_t cap, size_t *len);
    settings_io_status_t (*blob_set)(void *ctx, const char *key, const void *buf, size_t len);
    void *ctx;
} settings_io_t;

typedef struct {
    settings_io_t io;
    treadlink_config_t config;               // always sanitized
    char ota_token[OTA_TOKEN_MAX_LEN + 1];   // "" = OTA disabled
} settings_core_t;

void settings_core_load(settings_core_t *core, const settings_io_t *io);
bool settings_core_ota_enabled(const settings_core_t *core);
bool settings_core_ota_token_matches(const settings_core_t *core, const char *given);
