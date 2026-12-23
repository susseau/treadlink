#pragma once

#include <stdbool.h>
#include "workout.h"

// Target speed of a workout: the last commanded speed, or a console speed the
// workout adopted. Private to the component.

void workout_set_target(workout_t *w, float speed_kmh);
void workout_command_speed(workout_t *w, float speed_kmh, bool safety);
void workout_adopt_console_speed(workout_t *w);
