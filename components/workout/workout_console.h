#pragma once

#include "workout.h"

// Speed set on the treadmill console: lowers it to the maximum and adopts a
// manual change as the target. Private to the component.

void workout_console_watch(workout_t *w, float speed_kmh);
