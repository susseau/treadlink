#include "run_metrics.h"
#include <math.h>
#include <string.h>

#define SETTLED_AFTER_S 30

static uint32_t extend_streak(run_metrics_t *m, bool is_inside, uint32_t now_s);
static void note_inside(run_metrics_t *m, uint32_t now_s, uint32_t streak_s);
static void note_mean_sample(run_metrics_t *m, run_metrics_second_t second);
static void note_command_gap(run_metrics_t *m, uint32_t now_s);
static void note_direction(run_metrics_t *m, bool is_up);
static void note_step(run_metrics_t *m, float step_kmh, bool avg_in_range);

void run_metrics_init(run_metrics_t *m, run_metrics_range_t range)
{
    memset(m, 0, sizeof(*m));
    m->hr_low = range.hr_low;
    m->hr_high = range.hr_high;
    m->mean_from_s = range.mean_from_s;
    m->shortest_command_gap_s = UINT32_MAX;
}

void run_metrics_note_second(run_metrics_t *m, run_metrics_second_t second)
{
    bool is_inside = second.hr_bpm >= m->hr_low && second.hr_bpm <= m->hr_high;
    uint32_t streak_s = extend_streak(m, is_inside, second.now_s);
    if (is_inside) {
        note_inside(m, second.now_s, streak_s);
    } else if (m->entered_range && streak_s > m->longest_outside_after_entry_s) {
        m->longest_outside_after_entry_s = streak_s;
    }
    note_mean_sample(m, second);
    m->highest_speed_kmh = fmaxf(m->highest_speed_kmh, second.speed_kmh);
}

void run_metrics_note_command(run_metrics_t *m, run_metrics_command_t command)
{
    float change_kmh = command.to_kmh - command.from_kmh;
    note_command_gap(m, command.now_s);
    note_direction(m, change_kmh > 0.0f);
    note_step(m, fabsf(change_kmh), command.avg_in_range);
    m->last_command_s = command.now_s;
    m->command_count++;
}

float run_metrics_mean_hr_bpm(const run_metrics_t *m)
{
    return m->hr_count == 0 ? 0.0f : m->hr_sum_bpm / (float)m->hr_count;
}

// Returns how many seconds in a row the heart rate has been on this side of the range bounds
static uint32_t extend_streak(run_metrics_t *m, bool is_inside, uint32_t now_s)
{
    if (!m->has_streak || m->is_streak_inside != is_inside) {
        m->has_streak = true;
        m->is_streak_inside = is_inside;
        m->streak_start_s = now_s;
    }
    return now_s - m->streak_start_s + 1;
}

static void note_inside(run_metrics_t *m, uint32_t now_s, uint32_t streak_s)
{
    if (!m->entered_range) {
        m->entered_range = true;
        m->first_entry_s = now_s;
    }
    if (!m->settled && streak_s >= SETTLED_AFTER_S) {
        m->settled = true;
        m->settled_since_s = m->streak_start_s;
    }
}

static void note_mean_sample(run_metrics_t *m, run_metrics_second_t second)
{
    if (second.now_s <= m->mean_from_s) {
        return;
    }
    m->hr_sum_bpm += (float)second.hr_bpm;
    m->hr_count++;
}

static void note_command_gap(run_metrics_t *m, uint32_t now_s)
{
    if (m->command_count == 0) {
        return;
    }
    uint32_t gap_s = now_s - m->last_command_s;
    if (gap_s < m->shortest_command_gap_s) {
        m->shortest_command_gap_s = gap_s;
    }
}

static void note_direction(run_metrics_t *m, bool is_up)
{
    if (m->command_count > 0 && m->entered_range && is_up != m->was_last_command_up) {
        m->direction_changes_after_entry++;
    }
    m->was_last_command_up = is_up;
}

// A step counts as "in range" only after the first entry; every other step counts as outside
static void note_step(run_metrics_t *m, float step_kmh, bool avg_in_range)
{
    if (m->entered_range && avg_in_range) {
        m->largest_step_in_range_kmh = fmaxf(m->largest_step_in_range_kmh, step_kmh);
    } else {
        m->largest_step_outside_kmh = fmaxf(m->largest_step_outside_kmh, step_kmh);
    }
}
