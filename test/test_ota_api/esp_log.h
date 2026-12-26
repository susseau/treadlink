#pragma once

// Native stand-in for ESP-IDF esp_log.h: the log text is not part of the tested behaviour
#define ESP_LOGE(tag, ...) ((void)(tag))
