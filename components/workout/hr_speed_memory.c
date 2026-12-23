#include "hr_speed_memory.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define BLOB_VERSION 1
#define ENTRY_SIZE 4
#define DECIBPM_PER_BPM 10.0f
#define CMH_PER_KMH 100.0f  // hundredths of km/h
#define SLOT_WIDTH_DECIBPM 50
#define REACH_DECIBPM 100
#define SPEED_MAX_CMH 3000

static bool is_valid_entry(hr_speed_entry_t entry, size_t slot);
static void write_uint16(uint8_t *bytes, uint16_t value);
static uint16_t read_uint16(const uint8_t *bytes);

// The slot comes from the rounded heart rate, so 139.96 bpm goes where 140.0 is stored
void hr_speed_memory_put(hr_speed_memory_t *m, speed_point_t point)
{
    long hr_decibpm = lroundf(point.hr_bpm * DECIBPM_PER_BPM);
    long speed_cmh = lroundf(point.speed_kmh * CMH_PER_KMH);
    if (hr_decibpm < 0 || hr_decibpm >= HR_SPEED_MEMORY_SLOT_COUNT * SLOT_WIDTH_DECIBPM) return;
    if (speed_cmh <= 0 || speed_cmh > SPEED_MAX_CMH) return;

    m->entries[hr_decibpm / SLOT_WIDTH_DECIBPM] = (hr_speed_entry_t){
        .hr_decibpm = (uint16_t)hr_decibpm,
        .speed_cmh = (uint16_t)speed_cmh,
    };
}

// Slots go from the lowest heart rate, so the first of two equally distant points stays
bool hr_speed_memory_find(const hr_speed_memory_t *m, float center_bpm, speed_point_t *point)
{
    long center_decibpm = lroundf(center_bpm * DECIBPM_PER_BPM);
    long nearest_decibpm = REACH_DECIBPM + 1;
    for (size_t slot = 0; slot < HR_SPEED_MEMORY_SLOT_COUNT; slot++) {
        hr_speed_entry_t entry = m->entries[slot];
        if (entry.speed_cmh == 0) continue;

        long distance_decibpm = labs((long)entry.hr_decibpm - center_decibpm);
        if (distance_decibpm >= nearest_decibpm) continue;

        nearest_decibpm = distance_decibpm;
        point->hr_bpm = (float)entry.hr_decibpm / DECIBPM_PER_BPM;
        point->speed_kmh = (float)entry.speed_cmh / CMH_PER_KMH;
    }
    return nearest_decibpm <= REACH_DECIBPM;
}

// Written byte by byte: the layout must not depend on the padding and byte order of the chip
void hr_speed_memory_encode(const hr_speed_memory_t *m, uint8_t blob[HR_SPEED_MEMORY_BLOB_SIZE])
{
    blob[0] = BLOB_VERSION;
    for (size_t slot = 0; slot < HR_SPEED_MEMORY_SLOT_COUNT; slot++) {
        uint8_t *bytes = &blob[1 + slot * ENTRY_SIZE];
        write_uint16(bytes, m->entries[slot].hr_decibpm);
        write_uint16(bytes + 2, m->entries[slot].speed_cmh);
    }
}

bool hr_speed_memory_decode(hr_speed_memory_t *m, const uint8_t *blob, size_t length)
{
    memset(m, 0, sizeof(*m));
    if (length != HR_SPEED_MEMORY_BLOB_SIZE || blob[0] != BLOB_VERSION) return false;

    for (size_t slot = 0; slot < HR_SPEED_MEMORY_SLOT_COUNT; slot++) {
        const uint8_t *bytes = &blob[1 + slot * ENTRY_SIZE];
        hr_speed_entry_t entry = { .hr_decibpm = read_uint16(bytes), .speed_cmh = read_uint16(bytes + 2) };
        if (!is_valid_entry(entry, slot)) {
            memset(m, 0, sizeof(*m));
            return false;
        }
        m->entries[slot] = entry;
    }
    return true;
}

static bool is_valid_entry(hr_speed_entry_t entry, size_t slot)
{
    if (entry.speed_cmh == 0) return entry.hr_decibpm == 0;

    return entry.speed_cmh <= SPEED_MAX_CMH && entry.hr_decibpm / SLOT_WIDTH_DECIBPM == slot;
}

static void write_uint16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value & 0xFF);
    bytes[1] = (uint8_t)(value >> 8);
}

static uint16_t read_uint16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}
