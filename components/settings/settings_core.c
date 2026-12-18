#include "settings_core.h"
#include <stdint.h>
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

static void load_ota_token(settings_core_t *core)
{
    memset(core->ota_token, 0, sizeof(core->ota_token));
    size_t len = 0;
    if (core->io.blob_get(core->io.ctx, SETTINGS_KEY_OTA_TOKEN, core->ota_token,
                          sizeof(core->ota_token), &len) != SETTINGS_IO_OK) {
        core->ota_token[0] = '\0';
    }
    // A stored value without its terminator must not run past the buffer
    core->ota_token[sizeof(core->ota_token) - 1] = '\0';
}

void settings_core_load(settings_core_t *core, const settings_io_t *io)
{
    core->io = *io;
    load_config(core);
    load_ota_token(core);
}

bool settings_core_ota_enabled(const settings_core_t *core)
{
    return core->ota_token[0] != '\0';
}

bool settings_core_ota_token_matches(const settings_core_t *core, const char *given)
{
    return config_model_ota_token_matches(core->ota_token, given);
}
