#pragma once

#include "api_json.h"
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#define WEB_LOG_MAX_ENTRIES 50

esp_err_t web_log_init(void);

// Copies entries with id > after_id into out, oldest first, at most max;
// returns the number copied.
size_t web_log_snapshot(uint32_t after_id, api_log_entry_t *out, size_t max);
