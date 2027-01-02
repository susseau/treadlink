#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "workout.h"

// Speed jump of a running workout: picks the point it starts from, commands its
// speeds and watches their confirmation. Also tells the usual speed of a step.
// Private to the component.

void workout_jump_start(workout_t *w, uint32_t now_ms);
// true while the jump sets the speed; the tick that ends it already returns false
bool workout_jump_drive(workout_t *w, uint32_t now_ms);
void workout_jump_cancel(workout_t *w);
// Remembered speed for the middle of the range, within the limits of the workout;
// 0 when the memory has no point for the range
float workout_jump_usual_speed_kmh(const workout_t *w,
                                   const workout_step_t *step);
