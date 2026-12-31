#include "settings_core.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void load_config(settings_core_t *core)
{
    // Room for a longer blob of newer firmware, whose known fields survive a rollback
    uint8_t blob[SETTINGS_BLOB_MAX];
    size_t len = 0;
    if (core->io.blob_get(core->io.ctx, SETTINGS_KEY_CONFIG, blob, sizeof(blob), &len) != SETTINGS_IO_OK) {
        config_model_defaults(&core->config);
        return;
    }
    config_model_from_blob(blob, len, &core->config);
}

// A missing or unreadable value gives ""
static void load_text(const settings_io_t *io, const char *key, char *text, size_t size)
{
    memset(text, 0, size);
    size_t len = 0;
    if (io->blob_get(io->ctx, key, text, size, &len) != SETTINGS_IO_OK) {
        text[0] = '\0';
    }
    // A stored value without its terminator must not run past the buffer
    text[size - 1] = '\0';
}

void settings_core_load(settings_core_t *core, const settings_io_t *io)
{
    core->io = *io;
    load_config(core);
    load_text(io, SETTINGS_KEY_OTA_TOKEN, core->ota_token, sizeof(core->ota_token));
    load_text(io, SETTINGS_KEY_GARMIN_URL, core->garmin_url, sizeof(core->garmin_url));
}

bool settings_core_ota_enabled(const settings_core_t *core)
{
    return core->ota_token[0] != '\0';
}

bool settings_core_ota_token_matches(const settings_core_t *core, const char *given)
{
    return config_model_ota_token_matches(core->ota_token, given);
}

typedef struct {
    bool changed;
    const char *value;   // "" turns OTA off; valid only when changed
} token_write_t;

static settings_status_t merge_update(const settings_update_t *update, treadlink_config_t *config);
static settings_status_t token_change_status(config_model_ota_token_change_t change);
static token_write_t token_write_for(config_model_ota_token_change_t change, const settings_update_t *update);
static settings_result_t save_update(settings_core_t *core, const treadlink_config_t *config,
                                     const token_write_t *token);

static settings_result_t status_only(settings_status_t status)
{
    return (settings_result_t){.status = status};
}

settings_result_t settings_core_apply(settings_core_t *core, const settings_update_t *update,
                                      bool workout_active)
{
    treadlink_config_t merged = core->config;
    settings_status_t status = merge_update(update, &merged);
    if (status != SETTINGS_OK) {
        return status_only(status);
    }
    config_model_ota_token_change_t token_change = config_model_ota_token_change(
        core->ota_token, update->ota_token_current, update->ota_token, update->ota_disable);
    status = token_change_status(token_change);
    if (status != SETTINGS_OK) {
        return status_only(status);
    }
    // A running workout keeps the limits it started with
    if (workout_active && !config_model_limits_equal(&core->config, &merged)) {
        return status_only(SETTINGS_WORKOUT_ACTIVE);
    }
    config_model_sanitize(&merged);

    const token_write_t token = token_write_for(token_change, update);
    return save_update(core, &merged, &token);
}

static token_write_t token_write_for(config_model_ota_token_change_t change, const settings_update_t *update)
{
    return (token_write_t){
        .changed = change == OTA_TOKEN_SET || change == OTA_TOKEN_CLEAR,
        .value = change == OTA_TOKEN_SET ? update->ota_token : "",
    };
}

static bool merge_limits(const settings_update_t *update, treadlink_config_t *config);
static bool merge_cadence_and_wifi_mode(const settings_update_t *update, treadlink_config_t *config);
static void merge_other_fields(const settings_update_t *update, treadlink_config_t *config);

static settings_status_t merge_update(const settings_update_t *update, treadlink_config_t *config)
{
    if (!merge_limits(update, config)) {
        return SETTINGS_INVALID_LIMITS;
    }
    if (!merge_cadence_and_wifi_mode(update, config)) {
        return SETTINGS_INVALID_SETTINGS;
    }
    merge_other_fields(update, config);
    return SETTINGS_OK;
}

// Checked as int before narrowing: hr_max_bpm 376 would wrap to a valid uint8_t 120
static bool merge_limits(const settings_update_t *update, treadlink_config_t *config)
{
    float speed_max_kmh = update->has_speed_max_kmh ? update->speed_max_kmh : config->speed_max_kmh;
    float speed_min_kmh = update->has_speed_min_kmh ? update->speed_min_kmh : config->speed_min_kmh;
    int hr_max_bpm = update->has_hr_max_bpm ? update->hr_max_bpm : config->hr_max_bpm;
    if (!config_model_limits_valid(speed_max_kmh, speed_min_kmh, hr_max_bpm)) {
        return false;
    }
    config->speed_max_kmh = speed_max_kmh;
    config->speed_min_kmh = speed_min_kmh;
    config->hr_max_bpm = (uint8_t)hr_max_bpm;
    return true;
}

static bool merge_cadence_and_wifi_mode(const settings_update_t *update, treadlink_config_t *config)
{
    float cadence_factor = update->has_cadence_factor ? update->cadence_factor : config->cadence_factor;
    float cadence_offset = update->has_cadence_offset ? update->cadence_offset : config->cadence_offset;
    int wifi_mode = update->has_wifi_mode ? update->wifi_mode : config->wifi_mode;
    if (!config_model_settings_valid(cadence_factor, cadence_offset, wifi_mode)) {
        return false;
    }
    config->cadence_factor = cadence_factor;
    config->cadence_offset = cadence_offset;
    config->wifi_mode = (uint8_t)wifi_mode;
    return true;
}

static void merge_other_fields(const settings_update_t *update, treadlink_config_t *config)
{
    if (update->has_wifi_ssid)
        snprintf(config->wifi_ssid, sizeof(config->wifi_ssid), "%s", update->wifi_ssid);
    if (update->has_wifi_pass && update->wifi_pass[0] != '\0')
        snprintf(config->wifi_pass, sizeof(config->wifi_pass), "%s", update->wifi_pass);
    if (update->has_auto_connect)
        config->auto_connect = update->auto_connect;
    if (update->has_speed_is_mph)
        config->speed_is_mph = update->speed_is_mph;
}

static settings_status_t token_change_status(config_model_ota_token_change_t change)
{
    switch (change) {
    case OTA_TOKEN_INVALID:
        return SETTINGS_INVALID_TOKEN;
    case OTA_TOKEN_UNAUTHORIZED:
        return SETTINGS_UNAUTHORIZED;
    default:
        return SETTINGS_OK;
    }
}

static bool save_config_blob(settings_core_t *core, const treadlink_config_t *config);
static bool save_text(settings_core_t *core, const char *key, const char *text);
static bool is_wifi_changed(const treadlink_config_t *stored, const treadlink_config_t *config);

static settings_result_t save_update(settings_core_t *core, const treadlink_config_t *config,
                                     const token_write_t *token)
{
    settings_result_t result = status_only(SETTINGS_SAVE_FAILED);
    if (!save_config_blob(core, config)) {
        return result;
    }
    if (token->changed && !save_text(core, SETTINGS_KEY_OTA_TOKEN, token->value)) {
        // The old blob goes back so the stored config and token stay the pair kept in RAM
        result.restore_failed = !save_config_blob(core, &core->config);
        return result;
    }

    result.status = SETTINGS_OK;
    result.wifi_changed = is_wifi_changed(&core->config, config);
    core->config = *config;
    if (token->changed) {
        snprintf(core->ota_token, sizeof(core->ota_token), "%s", token->value);
    }
    return result;
}

static bool save_config_blob(settings_core_t *core, const treadlink_config_t *config)
{
    return core->io.blob_set(core->io.ctx, SETTINGS_KEY_CONFIG, config, sizeof(*config)) == SETTINGS_IO_OK;
}

static bool save_text(settings_core_t *core, const char *key, const char *text)
{
    return core->io.blob_set(core->io.ctx, key, text, strlen(text) + 1) == SETTINGS_IO_OK;
}

static bool is_wifi_changed(const treadlink_config_t *stored, const treadlink_config_t *config)
{
    return stored->wifi_mode != config->wifi_mode ||
           strcmp(stored->wifi_ssid, config->wifi_ssid) != 0 ||
           strcmp(stored->wifi_pass, config->wifi_pass) != 0;
}

settings_status_t settings_core_save_treadmill(settings_core_t *core, const settings_treadmill_t *treadmill)
{
    treadlink_config_t config = core->config;
    snprintf(config.treadmill_addr, sizeof(config.treadmill_addr), "%s", treadmill->addr);
    config.treadmill_addr_type = treadmill->addr_type;
    snprintf(config.treadmill_name, sizeof(config.treadmill_name), "%s", treadmill->name);
    config_model_sanitize(&config);
    if (!save_config_blob(core, &config)) {
        return SETTINGS_SAVE_FAILED;
    }
    core->config = config;
    return SETTINGS_OK;
}

settings_status_t settings_core_save_garmin_url(settings_core_t *core, const char *url)
{
    if (!config_model_garmin_url_valid(url)) {
        return SETTINGS_INVALID_SETTINGS;
    }
    if (!save_text(core, SETTINGS_KEY_GARMIN_URL, url)) {
        return SETTINGS_SAVE_FAILED;
    }
    snprintf(core->garmin_url, sizeof(core->garmin_url), "%s", url);
    return SETTINGS_OK;
}

bool settings_subscribers_add(settings_subscribers_t *subscribers, settings_change_cb_t cb)
{
    if (subscribers->count >= SETTINGS_MAX_SUBSCRIBERS) {
        return false;
    }
    subscribers->callbacks[subscribers->count++] = cb;
    return true;
}

void settings_subscribers_notify(const settings_subscribers_t *subscribers, settings_status_t status,
                                 const treadlink_config_t *config)
{
    if (status != SETTINGS_OK) {
        return;
    }
    for (size_t i = 0; i < subscribers->count; i++) {
        subscribers->callbacks[i](config);
    }
}
