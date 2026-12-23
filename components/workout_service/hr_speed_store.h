#pragma once

#include "hr_speed_memory.h"
#include "settings_core.h"

// Keeps the speed memory under one key of the settings storage.
// No ESP-IDF dependency: the service passes the NVS access and the log.

typedef struct {
    settings_io_t io;
    void (*log)(char level, const char *text, void *ctx);
} hr_speed_store_t;

// A missing key, a read error and damaged data give an empty memory
void hr_speed_store_load(const hr_speed_store_t *store,
                         hr_speed_memory_t *memory);
// One write attempt; a failed one goes to the log as W
void hr_speed_store_save(const hr_speed_store_t *store,
                         const hr_speed_memory_t *memory);
