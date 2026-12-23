#include "workout_report.h"
#include <math.h>

#define STOPPED_SPEED_KMH 0.05f
#define TRACE_01BPM_PER_BPM 10.0f
#define TRACE_001KMH_PER_KMH 100.0f
#define TRACE_0001KMH_PER_KMH 1000.0f

static uint32_t step_remaining_s(const workout_t *w, uint32_t now_ms);
static workout_trace_phase_t trace_phase(const workout_t *w);
static void add_trace_hr_average(const workout_t *w, uint32_t now_ms, workout_trace_row_t *row);
static void add_trace_increments(const workout_t *w, workout_trace_row_t *row);

workout_status_t workout_get_status(const workout_t *w, uint32_t now_ms)
{
    workout_status_t status = { .state = w->state };
    if (w->state == WORKOUT_IDLE) return status;

    const workout_step_t *step = &w->plan.steps[w->step_index];
    status.step = w->step_index + 1;
    status.step_count = w->plan.step_count;
    status.repeat = step->repeat;
    status.repeat_count = step->repeat_count;
    status.hr_low = (uint8_t)step->hr_low;
    status.hr_high = (uint8_t)step->hr_high;
    status.target_kmh = w->target_kmh;
    status.has_target = w->has_target;
    status.remaining_s = workout_remaining_s(w, now_ms);
    status.step_remaining_s = step_remaining_s(w, now_ms);
    status.has_next = w->step_index + 1 < w->plan.step_count;
    if (status.has_next) status.next_step = w->plan.steps[w->step_index + 1];
    return status;
}

// Derived from the remaining time of the workout, so both freeze together at Stop.
// Until the tick that changes the step, the time may already be past its end.
static uint32_t step_remaining_s(const workout_t *w, uint32_t now_ms)
{
    uint32_t remaining_s = workout_remaining_s(w, now_ms);
    uint32_t later_steps_s = workout_plan_duration_s(&w->plan) -
                             workout_plan_step_end_s(&w->plan, w->step_index);
    return remaining_s > later_steps_s ? remaining_s - later_steps_s : 0;
}

// The target is the workout's, so it also holds a console speed adopted without a command
workout_trace_row_t workout_trace_row(const workout_t *w, uint32_t now_ms)
{
    const workout_step_t *step = &w->plan.steps[w->step_index];
    workout_trace_row_t row = {
        .t_s = (uint16_t)(workout_running_ms(w, now_ms) / MS_PER_S),
        .state = workout_state_name(w->state),
        .hr_bpm = w->last_hr_bpm,
        .hr_low = (uint8_t)step->hr_low,
        .hr_high = (uint8_t)step->hr_high,
        .step = w->step_index + 1,
        .phase = trace_phase(w),
        .speed_001kmh = (uint16_t)lroundf(w->telemetry_kmh * TRACE_001KMH_PER_KMH),
        .has_target = w->has_target,
        .target_001kmh = (uint16_t)lroundf(w->target_kmh * TRACE_001KMH_PER_KMH),
    };
    add_trace_hr_average(w, now_ms, &row);
    add_trace_increments(w, &row);
    return row;
}

static workout_trace_phase_t trace_phase(const workout_t *w)
{
    if (w->state != WORKOUT_RUNNING) return WORKOUT_TRACE_PHASE_NONE;

    switch (speed_jump_phase(&w->jump)) {
    case SPEED_JUMP_BOOST: return WORKOUT_TRACE_PHASE_BOOST;
    case SPEED_JUMP_TARGET: return WORKOUT_TRACE_PHASE_TARGET;
    case SPEED_JUMP_OFF: break;
    }
    return WORKOUT_TRACE_PHASE_REGULATOR;
}

static void add_trace_hr_average(const workout_t *w, uint32_t now_ms, workout_trace_row_t *row)
{
    float average_bpm;
    row->has_hr_avg = hr_reg_average_bpm(&w->regulator, now_ms, &average_bpm);
    if (row->has_hr_avg) row->hr_avg_01bpm = (uint16_t)lroundf(average_bpm * TRACE_01BPM_PER_BPM);
}

// Outside running and in a jump the regulator does not compute, so its last
// increments would mislead
static void add_trace_increments(const workout_t *w, workout_trace_row_t *row)
{
    if (trace_phase(w) != WORKOUT_TRACE_PHASE_REGULATOR) return;

    hr_reg_cycle_t cycle = hr_reg_last_cycle(&w->regulator);
    row->has_increments = true;
    row->dv_p_0001kmh = (int16_t)lroundf(cycle.dv_p_kmh * TRACE_0001KMH_PER_KMH);
    row->dv_i_0001kmh = (int16_t)lroundf(cycle.dv_i_kmh * TRACE_0001KMH_PER_KMH);
}

uint32_t workout_remaining_s(const workout_t *w, uint32_t now_ms)
{
    uint32_t duration_s = workout_plan_duration_s(&w->plan);
    if (w->state == WORKOUT_ARMED) return duration_s;
    if (w->state == WORKOUT_STOPPED) return w->stopped_remaining_s;
    if (w->state == WORKOUT_FINISHED) return 0;

    uint32_t running_s = workout_running_ms(w, now_ms) / MS_PER_S;
    return running_s < duration_s ? duration_s - running_s : 0;
}

uint32_t workout_running_ms(const workout_t *w, uint32_t now_ms)
{
    return now_ms - w->running_since_ms;
}

bool workout_is_belt_moving(const workout_t *w)
{
    return w->telemetry_kmh > STOPPED_SPEED_KMH;
}

const char *workout_state_name(workout_state_t state)
{
    switch (state) {
    case WORKOUT_IDLE: return "idle";
    case WORKOUT_ARMED: return "armed";
    case WORKOUT_RUNNING: return "running";
    case WORKOUT_HR_LOST: return "hr_lost";
    case WORKOUT_HR_HIGH: return "hr_high";
    case WORKOUT_STOPPED: return "stopped";
    case WORKOUT_FINISHED: return "finished";
    }
    return "idle";
}
