#pragma once

#include <stddef.h>

// Native stand-in for ESP-IDF esp_random.h
void esp_fill_random(void *buf, size_t len);
