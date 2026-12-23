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

// One moment of the workout in physical units
typedef struct {
    const char *state;         // workout_state_name(), static string
    uint16_t t_s;              // seconds since running started
    uint8_t hr_bpm;            // 0 = none
    uint8_t hr_low, hr_high;
    uint8_t step;              // 1-based
    workout_trace_phase_t phase;
    bool has_hr_avg;
    float hr_avg_bpm;          // valid only with has_hr_avg
    float speed_kmh;
    bool has_target;
    float target_kmh;          // valid only with has_target
    bool has_increments;
    float dv_p_kmh, dv_i_kmh;  // valid only with has_increments
} workout_trace_sample_t;

// Private to workout_trace.c, the only file that knows the scale of the fields;
// public only for static allocation of workout_trace_t.
// Fields are ordered so that no padding goes between them on ESP32
typedef struct {
    const char *state;
    uint16_t t_s;
    uint8_t hr_bpm;
    uint8_t hr_low, hr_high;
    bool has_hr_avg, has_target, has_increments;
    uint8_t step;
    uint8_t phase;             // workout_trace_phase_t
    uint16_t hr_avg;
    uint16_t speed;
    uint16_t target;
    int16_t dv_p, dv_i;
} workout_trace_row_t;

// The whole buffer sits in RAM, so a bigger row costs WORKOUT_TRACE_CAPACITY times more
_Static_assert(sizeof(void *) != 4 || sizeof(workout_trace_row_t) == 24,
               "workout_trace_row_t must stay 24 bytes on ESP32");

// Fields are private to workout_trace.c; the type is public only for static allocation.
typedef struct { workout_trace_row_t rows[WORKOUT_TRACE_CAPACITY]; uint16_t count; } workout_trace_t;

void workout_trace_clear(workout_trace_t *trace);
// Rounds the values to the precision of the CSV; false when full
bool workout_trace_record(workout_trace_t *trace,
                          const workout_trace_sample_t *sample);
uint16_t workout_trace_count(const workout_trace_t *trace);

extern const char WORKOUT_TRACE_CSV_HEADER[];  // header line with "\n"
// Writes whole CSV lines from row first, as many as fit in buf with the final NUL;
// returns how many. 0 means either no row first or a buf too small for its line:
// compare first with workout_trace_count() to tell them apart.
uint16_t workout_trace_write_csv(const workout_trace_t *trace, uint16_t first,
                                 char *buf, size_t size);
