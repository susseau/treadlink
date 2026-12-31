#pragma once

#include "config_model.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SETTINGS_KEY_CONFIG "config"
#define SETTINGS_KEY_OTA_TOKEN "ota_token"
#define SETTINGS_KEY_GARMIN_URL "garmin_url"
// Largest config blob read; a newer layout over this size gives defaults after a rollback
#define SETTINGS_BLOB_MAX 512

typedef enum { SETTINGS_IO_OK, SETTINGS_IO_NOT_FOUND, SETTINGS_IO_ERROR } settings_io_status_t;

// blob_get: copies the whole stored value into buf; *len = its size.
// A value longer than cap is SETTINGS_IO_ERROR. Token and Garmin address are NUL-terminated strings.
typedef struct {
    settings_io_status_t (*blob_get)(void *ctx, const char *key, void *buf, size_t cap, size_t *len);
    settings_io_status_t (*blob_set)(void *ctx, const char *key, const void *buf, size_t len);
    void *ctx;
} settings_io_t;

typedef struct {
    settings_io_t io;
    treadlink_config_t config;               // always sanitized
    char ota_token[OTA_TOKEN_MAX_LEN + 1];   // "" = OTA disabled
    char garmin_url[GARMIN_URL_MAX_LEN + 1];   // "" = no address
} settings_core_t;

void settings_core_load(settings_core_t *core, const settings_io_t *io);
bool settings_core_ota_enabled(const settings_core_t *core);
bool settings_core_ota_token_matches(const settings_core_t *core, const char *given);

typedef enum {
    SETTINGS_OK,
    SETTINGS_INVALID_LIMITS,
    SETTINGS_INVALID_SETTINGS,
    SETTINGS_INVALID_TOKEN,
    SETTINGS_UNAUTHORIZED,
    SETTINGS_WORKOUT_ACTIVE,
    SETTINGS_SAVE_FAILED,
} settings_status_t;

typedef struct {
    settings_status_t status;
    bool wifi_changed;     // only with SETTINGS_OK: the device must restart
    bool restore_failed;   // SAVE_FAILED and the old config blob was not written back
} settings_result_t;

// Fields posted by the panel; has_* false = keep the stored value
typedef struct {
    bool has_speed_max_kmh; float speed_max_kmh;
    bool has_speed_min_kmh; float speed_min_kmh;
    bool has_hr_max_bpm;    int hr_max_bpm;
    bool has_cadence_factor; float cadence_factor;
    bool has_cadence_offset; float cadence_offset;
    bool has_wifi_mode;     int wifi_mode;
    bool has_wifi_ssid;     char wifi_ssid[33];
    bool has_wifi_pass;     char wifi_pass[65];   // "" keeps the stored password
    bool has_auto_connect;  bool auto_connect;
    bool has_speed_is_mph;  bool speed_is_mph;
    // +2: a posted token longer than OTA_TOKEN_MAX_LEN stays too long and is rejected
    char ota_token[OTA_TOKEN_MAX_LEN + 2];         // "" = none posted
    char ota_token_current[OTA_TOKEN_MAX_LEN + 2];
    bool ota_disable;
} settings_update_t;

// Validates and merges the update, saves the config blob and then a changed token.
// RAM changes only when every save succeeded; a rejected update saves nothing.
settings_result_t settings_core_apply(settings_core_t *core, const settings_update_t *update,
                                      bool workout_active);

typedef struct {
    const char *addr;    // "AA:BB:CC:DD:EE:FF"
    uint8_t addr_type;
    const char *name;
} settings_treadmill_t;

// Saves the treadmill into the config blob; RAM changes only after a successful save.
// SETTINGS_OK or SETTINGS_SAVE_FAILED
settings_status_t settings_core_save_treadmill(settings_core_t *core, const settings_treadmill_t *treadmill);

// Saves the address of the Garmin service under its own key, "" clears it; RAM changes only after
// a successful save. SETTINGS_OK, SETTINGS_INVALID_SETTINGS or SETTINGS_SAVE_FAILED
settings_status_t settings_core_save_garmin_url(settings_core_t *core, const char *url);

typedef void (*settings_change_cb_t)(const treadlink_config_t *config);
#define SETTINGS_MAX_SUBSCRIBERS 4

typedef struct {
    settings_change_cb_t callbacks[SETTINGS_MAX_SUBSCRIBERS];
    size_t count;
} settings_subscribers_t;

// false when all SETTINGS_MAX_SUBSCRIBERS slots are taken
bool settings_subscribers_add(settings_subscribers_t *subscribers, settings_change_cb_t cb);
// Calls every subscriber once with config when status is SETTINGS_OK; a rejected or failed change notifies nobody
void settings_subscribers_notify(const settings_subscribers_t *subscribers, settings_status_t status,
                                 const treadlink_config_t *config);
