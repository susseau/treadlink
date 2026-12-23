#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "speed_point.h"

// Speeds remembered between workouts: one point per 5 bpm of heart rate,
// the newest one. A jump takes the point nearest to the middle of its range.
// No ESP-IDF dependency; the blob is what the caller stores.

#define HR_SPEED_MEMORY_SLOT_COUNT 52  // 5 bpm each, from 0 bpm
#define HR_SPEED_MEMORY_BLOB_SIZE 209  // version byte + 52 slots of 2 x uint16

// Fields are private to hr_speed_memory.c; public only for static allocation
typedef struct {
    uint16_t hr_decibpm;    // 0.1 bpm
    uint16_t speed_cmh;     // 0.01 km/h; 0 = empty slot
} hr_speed_entry_t;

typedef struct {
    hr_speed_entry_t entries[HR_SPEED_MEMORY_SLOT_COUNT];
} hr_speed_memory_t;

// A point the blob cannot hold (above 30 km/h, speed 0) is not remembered
void hr_speed_memory_put(hr_speed_memory_t *m, speed_point_t point);
// Nearest point within 10 bpm of center_bpm; the lower heart rate wins a tie
bool hr_speed_memory_find(const hr_speed_memory_t *m, float center_bpm,
                          speed_point_t *point);
void hr_speed_memory_encode(const hr_speed_memory_t *m,
                            uint8_t blob[HR_SPEED_MEMORY_BLOB_SIZE]);
// false and an empty memory when the data is damaged
bool hr_speed_memory_decode(hr_speed_memory_t *m, const uint8_t *blob,
                            size_t length);
