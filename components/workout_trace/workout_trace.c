#include "workout_trace.h"
#include <string.h>

void workout_trace_clear(workout_trace_t *trace)
{
    trace->count = 0;
}

bool workout_trace_append(workout_trace_t *trace, const workout_trace_row_t *row)
{
    if (trace->count >= WORKOUT_TRACE_CAPACITY) {
        return false;
    }
    trace->rows[trace->count++] = *row;
    return true;
}

uint16_t workout_trace_count(const workout_trace_t *trace)
{
    return trace->count;
}

uint16_t workout_trace_copy(const workout_trace_t *trace, workout_trace_slice_t slice,
                            workout_trace_row_t *out)
{
    if (slice.first >= trace->count) {
        return 0;
    }
    uint16_t available = trace->count - slice.first;
    uint16_t copied = available < slice.max_rows ? available : slice.max_rows;
    memcpy(out, &trace->rows[slice.first], copied * sizeof(*out));
    return copied;
}
