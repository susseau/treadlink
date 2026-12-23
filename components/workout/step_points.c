#include "step_points.h"

#define WINDOW_MS 60000
// A shorter step ends before the heart rate settles
#define MIN_STEP_DURATION_S 180

static bool is_in_window(const step_points_t *p, uint32_t now_ms);
static bool average_point(const step_points_t *p, speed_point_t *average);

void step_points_begin(step_points_t *p, const workout_step_t *step,
                       uint32_t end_ms)
{
    p->is_measuring = step->duration_s >= MIN_STEP_DURATION_S;
    p->hr_low = (uint8_t)step->hr_low;
    p->hr_high = (uint8_t)step->hr_high;
    p->window_start_ms = end_ms - WINDOW_MS;
    p->hr_sum_bpm = 0;
    p->hr_count = 0;
    p->speed_sum_kmh = 0.0f;
    p->speed_count = 0;
}

void step_points_add_hr(step_points_t *p, uint8_t hr_bpm, uint32_t now_ms)
{
    if (!is_in_window(p, now_ms)) return;

    p->hr_sum_bpm += hr_bpm;
    p->hr_count++;
}

void step_points_add_speed(step_points_t *p, float speed_kmh, uint32_t now_ms)
{
    if (!is_in_window(p, now_ms)) return;

    p->speed_sum_kmh += speed_kmh;
    p->speed_count++;
}

void step_points_interrupt(step_points_t *p, uint32_t now_ms)
{
    if (is_in_window(p, now_ms)) p->is_measuring = false;
}

// The window has no upper end: the step lasts until the tick that ends it.
// Signed difference keeps the comparison right when the ms counter wraps
static bool is_in_window(const step_points_t *p, uint32_t now_ms)
{
    return p->is_measuring && (int32_t)(now_ms - p->window_start_ms) >= 0;
}

void step_points_end(step_points_t *p)
{
    bool was_measuring = p->is_measuring;
    p->is_measuring = false;
    speed_point_t average;
    if (!was_measuring || p->count >= WORKOUT_MAX_STEPS || !average_point(p, &average)) return;
    if (average.hr_bpm < (float)p->hr_low || average.hr_bpm > (float)p->hr_high) return;

    p->points[p->count] = (step_point_t){ .point = average, .hr_low = p->hr_low, .hr_high = p->hr_high };
    p->count++;
}

// false when the window got no heart rate or no speed
static bool average_point(const step_points_t *p, speed_point_t *average)
{
    if (p->hr_count == 0 || p->speed_count == 0) return false;

    average->hr_bpm = (float)p->hr_sum_bpm / (float)p->hr_count;
    average->speed_kmh = p->speed_sum_kmh / (float)p->speed_count;
    return true;
}

bool step_points_find(const step_points_t *p, const workout_step_t *step,
                      speed_point_t *point)
{
    for (uint8_t i = p->count; i > 0; i--) {
        const step_point_t *candidate = &p->points[i - 1];
        if (candidate->hr_low == step->hr_low && candidate->hr_high == step->hr_high) {
            *point = candidate->point;
            return true;
        }
    }
    return false;
}

uint8_t step_points_count(const step_points_t *p)
{
    return p->count;
}

speed_point_t step_points_at(const step_points_t *p, uint8_t index)
{
    return p->points[index].point;
}
