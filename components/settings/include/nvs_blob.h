#pragma once

#include "settings_core.h"
#include <stddef.h>

// NVS adapter of settings_io_t: every value lives in the "treadlink" namespace.
// ctx is unused; the seam passes one for the test fake.
settings_io_status_t nvs_blob_get(void *ctx, const char *key, void *buf, size_t cap, size_t *len);
settings_io_status_t nvs_blob_set(void *ctx, const char *key, const void *buf, size_t len);
