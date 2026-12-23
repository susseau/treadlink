#include "workout_trace.h"
#include <math.h>
#include <stdio.h>

#define DECIMAL_FIELD_SIZE 16

// Digits after the point in the CSV column; the row keeps the value at this precision
#define HR_AVG_DECIMALS 1
#define SPEED_DECIMALS 2      // the measured speed and the target
#define INCREMENT_DECIMALS 3

const char WORKOUT_TRACE_CSV_HEADER[] =
    "t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh,step,phase\n";

typedef struct { char text[DECIMAL_FIELD_SIZE]; } decimal_field_t;

static workout_trace_row_t encode_row(const workout_trace_sample_t *sample);
static long fixed_point(float value, int decimals);
static long optional_fixed_point(bool present, float value, int decimals);
static int format_line(const workout_trace_row_t *row, char *buf, size_t size);
static decimal_field_t decimal(int scaled, int decimals);
static decimal_field_t optional_decimal(bool present, int scaled, int decimals);
static float scale(int decimals);
static const char *phase_name(workout_trace_phase_t phase);

void workout_trace_clear(workout_trace_t *trace)
{
    trace->count = 0;
}

bool workout_trace_record(workout_trace_t *trace, const workout_trace_sample_t *sample)
{
    if (trace->count >= WORKOUT_TRACE_CAPACITY) {
        return false;
    }
    trace->rows[trace->count++] = encode_row(sample);
    return true;
}

static workout_trace_row_t encode_row(const workout_trace_sample_t *sample)
{
    return (workout_trace_row_t){
        .state = sample->state,
        .t_s = sample->t_s,
        .hr_bpm = sample->hr_bpm,
        .hr_low = sample->hr_low,
        .hr_high = sample->hr_high,
        .has_hr_avg = sample->has_hr_avg,
        .has_target = sample->has_target,
        .has_increments = sample->has_increments,
        .step = sample->step,
        .phase = sample->phase,
        .hr_avg = (uint16_t)optional_fixed_point(sample->has_hr_avg, sample->hr_avg_bpm, HR_AVG_DECIMALS),
        .speed = (uint16_t)fixed_point(sample->speed_kmh, SPEED_DECIMALS),
        .target = (uint16_t)optional_fixed_point(sample->has_target, sample->target_kmh, SPEED_DECIMALS),
        .dv_p = (int16_t)optional_fixed_point(sample->has_increments, sample->dv_p_kmh, INCREMENT_DECIMALS),
        .dv_i = (int16_t)optional_fixed_point(sample->has_increments, sample->dv_i_kmh, INCREMENT_DECIMALS),
    };
}

// The value rounded to `decimals` digits after the point, as an integer
static long fixed_point(float value, int decimals)
{
    return lroundf(value * scale(decimals));
}

// As fixed_point, but 0 when the value is absent
static long optional_fixed_point(bool present, float value, int decimals)
{
    return present ? fixed_point(value, decimals) : 0;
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
    decimal_field_t hr_avg = optional_decimal(row->has_hr_avg, row->hr_avg, HR_AVG_DECIMALS);
    decimal_field_t speed = decimal(row->speed, SPEED_DECIMALS);
    decimal_field_t target = optional_decimal(row->has_target, row->target, SPEED_DECIMALS);
    decimal_field_t dv_p = optional_decimal(row->has_increments, row->dv_p, INCREMENT_DECIMALS);
    decimal_field_t dv_i = optional_decimal(row->has_increments, row->dv_i, INCREMENT_DECIMALS);

    return snprintf(buf, size, "%u,%s,%u,%s,%s,%s,%u,%u,%s,%s,%u,%s\n",
                    (unsigned)row->t_s, row->state, (unsigned)row->hr_bpm, hr_avg.text, speed.text,
                    target.text, (unsigned)row->hr_low, (unsigned)row->hr_high, dv_p.text, dv_i.text,
                    (unsigned)row->step, phase_name(row->phase));
}

// Fixed-point value with `decimals` digits after the point
static decimal_field_t decimal(int scaled, int decimals)
{
    decimal_field_t field;
    snprintf(field.text, sizeof field.text, "%.*f", decimals, (double)scaled / scale(decimals));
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

// Fixed-point units per one; the only place that turns decimals into a multiplier
static float scale(int decimals)
{
    static const float scales[] = {1.0f, 10.0f, 100.0f, 1000.0f};
    return scales[decimals];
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
