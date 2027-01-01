#pragma once

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

// 16 hex digits and the terminator
#define WORKOUT_ID_TEXT_SIZE 17

// Text, not a number: a JSON number holds only 53 bits exactly. The status and the plan must give
// the same text, because the tablet page compares them.
static inline void write_workout_id_text(uint64_t workout_id, char text[WORKOUT_ID_TEXT_SIZE])
{
    snprintf(text, WORKOUT_ID_TEXT_SIZE, "%016" PRIx64, workout_id);
}
