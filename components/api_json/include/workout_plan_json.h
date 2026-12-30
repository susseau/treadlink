#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "workout_plan.h"

// Parses the POST /api/workout/start body {"name", "jump", "steps":[<step or group>, ...]} and
// expands its groups. A step is {"hr_low","hr_high","duration_s"}, a group {"repeat","steps":[<step>, ...]}.
// text ends with a NUL at position length. false on a syntax, type or structure error;
// ranges and times are left to workout_plan_is_valid. A wrong name is no error: it is cut or left
// empty. No ESP-IDF dependency.
bool workout_plan_json_parse(const char *text, size_t length, workout_plan_t *plan);
