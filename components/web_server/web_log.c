#include "web_log.h"
#include "web_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>

#define LOG_MAX_LEN 128

typedef struct {
    uint32_t id;
    char level;
    char text[LOG_MAX_LEN];
} log_entry_t;

static SemaphoreHandle_t s_log_mutex;
static log_entry_t s_log_ring[WEB_LOG_MAX_ENTRIES];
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

    log_entry_t *e = &s_log_ring[s_log_write_idx % WEB_LOG_MAX_ENTRIES];
    e->id = s_log_next_id++;
    e->level = level;

    va_list args;
    va_start(args, fmt);
    vsnprintf(e->text, LOG_MAX_LEN, fmt, args);
    va_end(args);

    s_log_write_idx++;
    xSemaphoreGive(s_log_mutex);
}

int web_log_render_json(uint32_t after_id, char *buf, size_t buf_size)
{
    int pos = 0;
    buf[pos++] = '[';

    xSemaphoreTake(s_log_mutex, portMAX_DELAY);
    uint32_t start = s_log_write_idx < WEB_LOG_MAX_ENTRIES ? 0 : s_log_write_idx - WEB_LOG_MAX_ENTRIES;
    bool first = true;
    for (uint32_t i = start; i < s_log_write_idx; i++) {
        const log_entry_t *e = &s_log_ring[i % WEB_LOG_MAX_ENTRIES];
        if (e->id > after_id) {
            char escaped[LOG_MAX_LEN * 2];
            web_log_json_escape(escaped, sizeof(escaped), e->text);
            pos += snprintf(buf + pos, buf_size - pos,
                "%s{\"id\":%lu,\"level\":\"%c\",\"text\":\"%s\"}",
                first ? "" : ",",
                (unsigned long)e->id, e->level, escaped);
            first = false;
        }
    }
    xSemaphoreGive(s_log_mutex);

    buf[pos++] = ']';
    buf[pos] = '\0';
    return pos;
}

void web_log_json_escape(char *dst, size_t dst_size, const char *src)
{
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 6 < dst_size; i++) {
        char c = src[i];
        if (c == '"')       { dst[j++] = '\\'; dst[j++] = '"'; }
        else if (c == '\\') { dst[j++] = '\\'; dst[j++] = '\\'; }
        else if (c == '\n') { dst[j++] = '\\'; dst[j++] = 'n'; }
        else if (c == '\r') { dst[j++] = '\\'; dst[j++] = 'r'; }
        else if (c == '\t') { dst[j++] = '\\'; dst[j++] = 't'; }
        else                { dst[j++] = c; }
    }
    dst[j] = '\0';
}
