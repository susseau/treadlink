#pragma once

// Native stand-in for ESP-IDF logging: messages are dropped
static inline void esp_log_stub(const char *tag, const char *format, ...)
{
    (void)tag;
    (void)format;
}

#define ESP_LOGD(tag, ...) esp_log_stub(tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) esp_log_stub(tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) esp_log_stub(tag, __VA_ARGS__)
#define ESP_LOGE(tag, ...) esp_log_stub(tag, __VA_ARGS__)
#define ESP_LOG_BUFFER_HEX_LEVEL(tag, buffer, len, level) ((void)(tag), (void)(buffer), (void)(len))
