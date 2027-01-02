#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "workout.h"

// Parses the POST /api/workout/start body {"name", "jump", "steps":[<step or group>, ...]} and
// expands its groups. A step is {"hr_low","hr_high","duration_s","kind"}, a group
// {"repeat","steps":[<step>, ...]}. text ends with a NUL at position length. false on a syntax, type or
// structure error; ranges and times are left to workout_plan_is_valid. A wrong name is no error: it is
// cut or left empty. "kind" is optional: a missing one, another type and an unknown name give
// WORKOUT_STEP_NONE and never reject the workout. No ESP-IDF dependency.
bool workout_plan_json_parse(const char *text, size_t length, workout_plan_t *plan);

// Writes the GET /api/workout/plan response
// {"id", "speed_min_kmh", "speed_max_kmh",
// "steps":[{"hr_low","hr_high","duration_s","kind","usual_speed_kmh"}, ...]} with the groups already
// expanded; "kind" is null for WORKOUT_STEP_NONE. The speeds have one decimal place. "speed_min_kmh" and
// "speed_max_kmh" are the limits from the start of the workout, and "usual_speed_kmh" is null for a step
// without a usual speed. Returns the length without the NUL, or 0 when the text with its NUL does not fit
// in size. Uses no heap.
size_t workout_plan_json_write(const workout_started_plan_t *started,
                               uint64_t id, char *buf, size_t size);
