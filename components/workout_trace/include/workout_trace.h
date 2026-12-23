#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Workout trace: one row every 5 s kept in RAM for a single workout, and its CSV
// line. Recording stops once the buffer is full; the workout goes on.
// No ESP-IDF dependency.

#define WORKOUT_TRACE_CAPACITY 1440   // 2 h every 5 s

// What drives the speed; NONE outside running
typedef enum {
    WORKOUT_TRACE_PHASE_NONE, WORKOUT_TRACE_PHASE_BOOST, WORKOUT_TRACE_PHASE_TARGET,
    WORKOUT_TRACE_PHASE_REGULATOR,
} workout_trace_phase_t;

// Fields are ordered so that no padding goes between them on ESP32
typedef struct {
    const char *state;         // workout_state_name(), static string
    uint16_t t_s;              // seconds since running started
    uint8_t hr_bpm;            // 0 = none
    uint8_t hr_low, hr_high;
    bool has_hr_avg, has_target, has_increments;
    uint8_t step;              // 1-based
    uint8_t phase;             // workout_trace_phase_t
    uint16_t hr_avg_01bpm;
    uint16_t speed_001kmh;
    uint16_t target_001kmh;
    int16_t dv_p_0001kmh, dv_i_0001kmh;
} workout_trace_row_t;

// The whole buffer sits in RAM, so a bigger row costs WORKOUT_TRACE_CAPACITY times more
_Static_assert(sizeof(void *) != 4 || sizeof(workout_trace_row_t) == 24,
               "workout_trace_row_t must stay 24 bytes on ESP32");

// Fields are private to workout_trace.c; the type is public only for static allocation.
typedef struct { workout_trace_row_t rows[WORKOUT_TRACE_CAPACITY]; uint16_t count; } workout_trace_t;

void workout_trace_clear(workout_trace_t *trace);
bool workout_trace_append(workout_trace_t *trace, const workout_trace_row_t *row);  // false when full
uint16_t workout_trace_count(const workout_trace_t *trace);
typedef struct { uint16_t first; uint16_t max_rows; } workout_trace_slice_t;
// Copies up to slice.max_rows rows from index slice.first; returns how many
uint16_t workout_trace_copy(const workout_trace_t *trace, workout_trace_slice_t slice,
                            workout_trace_row_t *out);

extern const char WORKOUT_TRACE_CSV_HEADER[];  // header line with "\n"
// One CSV line with "\n"; returns the snprintf length
int workout_trace_format_csv(const workout_trace_row_t *row, char *buf, size_t size);
