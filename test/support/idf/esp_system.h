#pragma once

#include <stdint.h>

// Native stand-in for ESP-IDF esp_system.h; unlike the real one, esp_restart returns
void esp_restart(void);
uint32_t esp_get_free_heap_size(void);
uint32_t esp_get_minimum_free_heap_size(void);
