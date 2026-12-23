#include "workout_trace.h"
#include <stdio.h>

#define DECIMAL_FIELD_SIZE 16

const char WORKOUT_TRACE_CSV_HEADER[] =
    "t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh,step,phase\n";

typedef struct { char text[DECIMAL_FIELD_SIZE]; } decimal_field_t;

static int format_line(const workout_trace_row_t *row, char *buf, size_t size);
static decimal_field_t decimal(int scaled, int decimals);
static decimal_field_t optional_decimal(bool present, int scaled, int decimals);
static const char *phase_name(workout_trace_phase_t phase);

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

uint16_t workout_trace_write_csv(const workout_trace_t *trace, uint16_t first, char *buf, size_t size)
{
    if (size == 0) {
        return 0;
    }

    size_t length = 0;
    uint16_t index = first;
    while (index < trace->count) {
        size_t space = size - length;
        int line_length = format_line(&trace->rows[index], buf + length, space);
        if (line_length < 0 || (size_t)line_length >= space) {
            break;
        }
        length += (size_t)line_length;
        index++;
    }
    buf[length] = '\0';  // drops the part of a line that did not fit
    return index - first;
}

// One CSV line with "\n"; returns the snprintf length
static int format_line(const workout_trace_row_t *row, char *buf, size_t size)
{
    decimal_field_t hr_avg = optional_decimal(row->has_hr_avg, row->hr_avg_01bpm, 1);
    decimal_field_t speed = decimal(row->speed_001kmh, 2);
    decimal_field_t target = optional_decimal(row->has_target, row->target_001kmh, 2);
    decimal_field_t dv_p = optional_decimal(row->has_increments, row->dv_p_0001kmh, 3);
    decimal_field_t dv_i = optional_decimal(row->has_increments, row->dv_i_0001kmh, 3);

    return snprintf(buf, size, "%u,%s,%u,%s,%s,%s,%u,%u,%s,%s,%u,%s\n",
                    (unsigned)row->t_s, row->state, (unsigned)row->hr_bpm, hr_avg.text, speed.text,
                    target.text, (unsigned)row->hr_low, (unsigned)row->hr_high, dv_p.text, dv_i.text,
                    (unsigned)row->step, phase_name(row->phase));
}

// Fixed-point value with `decimals` digits after the point
static decimal_field_t decimal(int scaled, int decimals)
{
    static const double divisors[] = {1.0, 10.0, 100.0, 1000.0};
    decimal_field_t field;
    snprintf(field.text, sizeof field.text, "%.*f", decimals, scaled / divisors[decimals]);
    return field;
}

// As decimal, but empty text when the value is absent
static decimal_field_t optional_decimal(bool present, int scaled, int decimals)
{
    if (!present) {
        return (decimal_field_t){.text = ""};
    }
    return decimal(scaled, decimals);
}

static const char *phase_name(workout_trace_phase_t phase)
{
    switch (phase) {
    case WORKOUT_TRACE_PHASE_NONE: return "";
    case WORKOUT_TRACE_PHASE_BOOST: return "boost";
    case WORKOUT_TRACE_PHASE_TARGET: return "target";
    case WORKOUT_TRACE_PHASE_REGULATOR: return "regulator";
    }
    return "";
}
