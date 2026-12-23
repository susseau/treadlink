#include "hr_speed_store.h"
#include <string.h>

static const char *HR_SPEED_KEY = "hr_speed";

void hr_speed_store_load(const hr_speed_store_t *store, hr_speed_memory_t *memory)
{
    uint8_t blob[HR_SPEED_MEMORY_BLOB_SIZE];
    size_t length = 0;
    settings_io_status_t status = store->io.blob_get(store->io.ctx, HR_SPEED_KEY, blob, sizeof(blob), &length);
    if (status != SETTINGS_IO_OK) {
        memset(memory, 0, sizeof(*memory));
        return;
    }
    hr_speed_memory_decode(memory, blob, length);
}

void hr_speed_store_save(const hr_speed_store_t *store, const hr_speed_memory_t *memory)
{
    uint8_t blob[HR_SPEED_MEMORY_BLOB_SIZE];
    hr_speed_memory_encode(memory, blob);
    settings_io_status_t status = store->io.blob_set(store->io.ctx, HR_SPEED_KEY, blob, sizeof(blob));
    if (status != SETTINGS_IO_OK) store->log('W', "Nie zapisano pamięci prędkości", NULL);
}
