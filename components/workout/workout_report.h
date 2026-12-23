#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "workout.h"

// Read-only view of a workout: its clock, its belt and the samples of its trace.
// Private to the component; the public status is in workout.h.

#define MS_PER_S 1000

uint32_t workout_running_ms(const workout_t *w, uint32_t now_ms);
uint32_t workout_remaining_s(const workout_t *w, uint32_t now_ms);
workout_trace_sample_t workout_trace_sample(const workout_t *w, uint32_t now_ms);
bool workout_is_belt_moving(const workout_t *w);
