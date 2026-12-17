#include "web_log.h"
#include "web_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

static SemaphoreHandle_t s_log_mutex;
static api_log_entry_t s_log_ring[WEB_LOG_MAX_ENTRIES];
static uint32_t s_log_write_idx;
static uint32_t s_log_next_id = 1;

esp_err_t web_log_init(void)
{
    s_log_mutex = xSemaphoreCreateMutex();
    if (s_log_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    memset(s_log_ring, 0, sizeof(s_log_ring));
    s_log_write_idx = 0;
    s_log_next_id = 1;
    return ESP_OK;
}

void web_log(char level, const char *fmt, ...)
{
    if (!s_log_mutex) return;
    xSemaphoreTake(s_log_mutex, portMAX_DELAY);

    api_log_entry_t *e = &s_log_ring[s_log_write_idx % WEB_LOG_MAX_ENTRIES];
    e->id = s_log_next_id++;
    e->level = level;

    va_list args;
    va_start(args, fmt);
    vsnprintf(e->text, sizeof(e->text), fmt, args);
    va_end(args);

    s_log_write_idx++;
    xSemaphoreGive(s_log_mutex);
}

size_t web_log_snapshot(uint32_t after_id, api_log_entry_t *out, size_t max)
{
    size_t copied = 0;

    xSemaphoreTake(s_log_mutex, portMAX_DELAY);
    uint32_t start = s_log_write_idx < WEB_LOG_MAX_ENTRIES ? 0 : s_log_write_idx - WEB_LOG_MAX_ENTRIES;
    for (uint32_t i = start; i < s_log_write_idx && copied < max; i++) {
        const api_log_entry_t *e = &s_log_ring[i % WEB_LOG_MAX_ENTRIES];
        if (e->id <= after_id) {
            continue;
        }
        out[copied++] = *e;
    }
    xSemaphoreGive(s_log_mutex);

    return copied;
}
