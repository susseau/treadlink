#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "speed_point.h"
#include "workout_plan.h"

// Heart rate and speed the steps of one workout settled at: the averages of the
// last 60 s of every step that lasted long enough, ran without an interruption
// and ended inside its range.
// No ESP-IDF dependency; the caller passes time in ms.

// Fields are private to step_points.c; public only for static allocation
typedef struct {
    speed_point_t point;
    uint8_t hr_low;
    uint8_t hr_high;
} step_point_t;

typedef struct {
    step_point_t points[WORKOUT_MAX_STEPS];  // only steps that left a point
    uint8_t count;
    bool is_measuring;         // the current step can still leave a point
    uint8_t hr_low;            // of the measured step
    uint8_t hr_high;
    uint32_t window_start_ms;
    uint32_t hr_sum_bpm;
    uint32_t hr_count;
    float speed_sum_kmh;
    uint32_t speed_count;
} step_points_t;

// Measures the last 60 s of a step that ends at end_ms;
// a step under 180 s is not measured
void step_points_begin(step_points_t *p, const workout_step_t *step,
                       uint32_t end_ms);
void step_points_add_hr(step_points_t *p, uint8_t hr_bpm, uint32_t now_ms);
void step_points_add_speed(step_points_t *p, float speed_kmh, uint32_t now_ms);
// The workout was not running or the belt stood:
// inside the window the step loses its point
void step_points_interrupt(step_points_t *p, uint32_t now_ms);
// Keeps the point when the average lies in the range, ends included
void step_points_end(step_points_t *p);
// Latest point of an ended step with the same range; false when there is none
bool step_points_find(const step_points_t *p, const workout_step_t *step,
                      speed_point_t *point);
// Points in the order of the steps, index < step_points_count
uint8_t step_points_count(const step_points_t *p);
speed_point_t step_points_at(const step_points_t *p, uint8_t index);
