#include "workout_jump.h"
#include <math.h>
#include <stdio.h>
#include "workout_report.h"
#include "workout_target.h"

#define JUMP_CONFIRM_MS 30000
#define LOG_TEXT_SIZE 96

// Point the target speed of a jump is computed from, and where it comes from
typedef struct { speed_point_t point; const char *source; bool is_estimated; } jump_reference_t;

static float step_center_bpm(const workout_step_t *step);
static jump_reference_t jump_reference(const workout_t *w, speed_point_t current);
static void log_jump(workout_t *w, const char *source);
static void command_jump_speed(workout_t *w, uint32_t now_ms);
static bool is_jump_confirmation_overdue(const workout_t *w, uint32_t now_ms);
static void on_jump_unconfirmed(workout_t *w);
static void advance_jump(workout_t *w, uint32_t now_ms);

// Without a jump the regulator alone leads the speed into the new range
void workout_jump_start(workout_t *w, uint32_t now_ms)
{
    if (w->state != WORKOUT_RUNNING || !workout_is_belt_moving(w) || w->over_max_latched) return;
    float average_bpm;
    if (!hr_reg_average_bpm(&w->regulator, now_ms, &average_bpm)) return;

    const workout_step_t *step = &w->plan.steps[w->step_index];
    speed_point_t current = { .hr_bpm = average_bpm, .speed_kmh = w->telemetry_kmh };
    jump_reference_t reference = jump_reference(w, current);
    speed_jump_start_t start = {
        .current = current,
        .reference = reference.point,
        .is_estimated = reference.is_estimated,
        .center_bpm = step_center_bpm(step),
        .speed_min_kmh = w->limits.speed_min_kmh,
        .speed_max_kmh = w->limits.speed_max_kmh,
        .allows_boost = w->plan.jump == WORKOUT_JUMP_BOOST,
    };
    speed_jump_start(&w->jump, &start, now_ms);
    log_jump(w, reference.source);
    command_jump_speed(w, now_ms);
}

static float step_center_bpm(const workout_step_t *step)
{
    return ((float)step->hr_low + (float)step->hr_high) / 2.0f;
}

static jump_reference_t jump_reference(const workout_t *w, speed_point_t current)
{
    const workout_step_t *step = &w->plan.steps[w->step_index];
    speed_point_t repeated;
    if (step_points_find(&w->step_points, step, &repeated)) {
        return (jump_reference_t){ .point = repeated, .source = "poprzednie powtórzenie" };
    }
    speed_point_t remembered;
    if (hr_speed_memory_find(&w->memory, step_center_bpm(step), &remembered)) {
        return (jump_reference_t){ .point = remembered, .source = "pamięć" };
    }
    return (jump_reference_t){ .point = current, .source = "oszacowanie", .is_estimated = true };
}

static void log_jump(workout_t *w, const char *source)
{
    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Krok %u: skok do %.1f km/h, źródło: %s", (unsigned)(w->step_index + 1),
             (double)speed_jump_target_kmh(&w->jump), source);
    w->io.log('I', text, w->io.ctx);
}

// An unconfirmed target means the belt is still changing speed, so a telemetry
// that happens to match says nothing and the command goes
static void command_jump_speed(workout_t *w, uint32_t now_ms)
{
    float speed_kmh = speed_jump_speed_kmh(&w->jump);
    bool at_speed = fabsf(speed_kmh - w->telemetry_kmh) < HR_REG_MIN_CHANGE_KMH;
    if (!at_speed || !w->target_confirmed) {
        workout_regulate_speed(w, speed_kmh);
        w->jump_command_ms = now_ms;
        return;
    }
    workout_set_target(w, speed_kmh);
    w->target_confirmed = true;
}

// The deadline goes first, so an overdue jump sends no further command
bool workout_jump_drive(workout_t *w, uint32_t now_ms)
{
    if (is_jump_confirmation_overdue(w, now_ms)) on_jump_unconfirmed(w);
    if (speed_jump_phase(&w->jump) == SPEED_JUMP_OFF) return false;

    advance_jump(w, now_ms);
    if (speed_jump_phase(&w->jump) != SPEED_JUMP_OFF) return true;

    hr_reg_resync(&w->regulator);
    return false;
}

static bool is_jump_confirmation_overdue(const workout_t *w, uint32_t now_ms)
{
    if (speed_jump_phase(&w->jump) == SPEED_JUMP_OFF || w->target_confirmed) return false;

    return now_ms - w->jump_command_ms >= JUMP_CONFIRM_MS;
}

// The regulator takes over from the speed the belt really has
static void on_jump_unconfirmed(workout_t *w)
{
    speed_jump_cancel(&w->jump);
    workout_adopt_console_speed(w);
    w->io.log('W', "Brak potwierdzenia skoku prędkości w 30 s", w->io.ctx);
}

static void advance_jump(workout_t *w, uint32_t now_ms)
{
    speed_jump_cycle_t cycle = { .now_ms = now_ms };
    cycle.has_average = hr_reg_average_bpm(&w->regulator, now_ms, &cycle.average_bpm);
    if (speed_jump_advance(&w->jump, &cycle)) command_jump_speed(w, now_ms);
}

// The regulator restarts from the telemetry speed, without its corrections from before the jump
void workout_jump_cancel(workout_t *w)
{
    if (speed_jump_phase(&w->jump) == SPEED_JUMP_OFF) return;

    speed_jump_cancel(&w->jump);
    hr_reg_resync(&w->regulator);
}

float workout_jump_usual_speed_kmh(const workout_t *w,
                                   const workout_step_t *step)
{
    float center_bpm = step_center_bpm(step);
    speed_point_t remembered;
    if (!hr_speed_memory_find(&w->memory, center_bpm, &remembered)) return 0;

    hr_reg_speed_limits_t limits = { .min_kmh = w->limits.speed_min_kmh, .max_kmh = w->limits.speed_max_kmh };
    return hr_reg_round_speed(speed_jump_speed_at(remembered, center_bpm), limits);
}
