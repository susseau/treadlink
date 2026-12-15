#pragma once

#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#define WEB_LOG_MAX_ENTRIES 50

// Max per entry: {"id":99999,"level":"W","text":"..."} ≈ 180 bytes
// 50 entries * 180 + brackets + commas ≈ 9200 bytes
#define WEB_LOG_JSON_BUF_SIZE (WEB_LOG_MAX_ENTRIES * 180 + 64)

esp_err_t web_log_init(void);

// Writes a JSON array of log entries with id > after_id into buf and
// returns its length.
int web_log_render_json(uint32_t after_id, char *buf, size_t buf_size);

void web_log_json_escape(char *dst, size_t dst_size, const char *src);
