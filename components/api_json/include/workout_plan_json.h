#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "workout_plan.h"

// Parses the POST /api/workout/start body {"steps":[{"hr_low","hr_high","duration_s"}, ...]}.
// text ends with a NUL at position length. false on a syntax, type or structure error;
// ranges and times are left to workout_plan_is_valid. No ESP-IDF dependency.
bool workout_plan_json_parse(const char *text, size_t length, workout_plan_t *plan);
