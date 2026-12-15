#include "workout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MIN_DURATION_S 60
#define MAX_DURATION_S 7200
#define MS_PER_S 1000
#define HR_FRESH_MS 5000
#define BELT_STOP_MS 10000
#define STOPPED_SPEED_KMH 0.05f
#define CONFIRM_TOLERANCE_KMH 0.15f
#define MANUAL_CHANGE_KMH 0.3f
// Margin for the echo of the limit in mph mode, e.g. 6.84 mph = 11.008 km/h
#define MAX_SPEED_ECHO_KMH 0.05f
#define LOG_TEXT_SIZE 64

static bool is_plan_valid(const workout_plan_t *plan, const workout_limits_t *limits);
static void note_elapsed(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void enter_running(workout_t *w, uint32_t now_ms);
static void command_min_speed(workout_t *w);
static void set_target(workout_t *w, float speed_kmh);
static void on_moving_belt_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void end_when_belt_stands_long(workout_t *w, uint32_t now_ms);
static void record_hr(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms);
static void follow_console_speed(workout_t *w, float speed_kmh);
static void adopt_manual_change(workout_t *w, float speed_kmh);
static void regulate(workout_t *w, uint32_t now_ms);
static uint32_t running_ms(const workout_t *w, uint32_t now_ms);

void workout_init(workout_t *w, const workout_io_t *io, const hr_reg_params_t *params)
{
    memset(w, 0, sizeof(*w));
    w->io = *io;
    w->params = *params;
    w->state = WORKOUT_IDLE;
}

workout_start_result_t workout_start(workout_t *w, const workout_plan_t *plan,
                                     const workout_limits_t *limits, bool has_control,
                                     uint32_t now_ms)
{
    (void)now_ms;
    if (w->state != WORKOUT_IDLE) return WORKOUT_START_ACTIVE;
    if (!is_plan_valid(plan, limits)) return WORKOUT_START_INVALID;
    if (!has_control) return WORKOUT_START_NO_CONTROL;

    workout_io_t io = w->io;
    hr_reg_params_t params = w->params;
    workout_init(w, &io, &params);
    w->plan = *plan;
    w->limits = *limits;
    w->floor_kmh = limits->speed_min_kmh;
    hr_reg_init(&w->regulator, &w->params, plan->hr_low, plan->hr_high);
    w->state = WORKOUT_ARMED;
    return WORKOUT_START_OK;
}

static bool is_plan_valid(const workout_plan_t *plan, const workout_limits_t *limits)
{
    return plan->hr_low < plan->hr_high && plan->hr_high <= limits->hr_max_bpm &&
           plan->duration_s >= MIN_DURATION_S && plan->duration_s <= MAX_DURATION_S;
}

void workout_stop(workout_t *w)
{
    w->state = WORKOUT_IDLE;
}

void workout_on_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    if (w->state == WORKOUT_IDLE) return;

    note_elapsed(w, t, now_ms);
    w->telemetry_kmh = t->speed_kmh;
    if (w->state == WORKOUT_ARMED) {
        if (t->has_elapsed && t->elapsed_s > w->first_elapsed_s) enter_running(w, now_ms);
        return;
    }
    if (t->speed_kmh <= STOPPED_SPEED_KMH) {
        end_when_belt_stands_long(w, now_ms);
        return;
    }
    w->belt_standing = false;
    if (w->state == WORKOUT_RUNNING) on_moving_belt_telemetry(w, t, now_ms);
}

static void note_elapsed(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    if (!t->has_elapsed) return;

    if (!w->has_previous_elapsed) {
        w->first_elapsed_s = t->elapsed_s;
    } else if (t->elapsed_s > w->previous_elapsed_s) {
        w->last_elapsed_rise_ms = now_ms;
    }
    w->has_previous_elapsed = true;
    w->previous_elapsed_s = t->elapsed_s;
}

static void enter_running(workout_t *w, uint32_t now_ms)
{
    w->state = WORKOUT_RUNNING;
    w->running_since_ms = now_ms;
    w->last_elapsed_rise_ms = now_ms;
    w->last_hr_packet_ms = now_ms;
    command_min_speed(w);
}

// A console speed at or below the minimum is the user's choice and is never raised
static void command_min_speed(workout_t *w)
{
    if (w->telemetry_kmh <= w->limits.speed_min_kmh) return;

    set_target(w, w->limits.speed_min_kmh);
    w->io.set_speed(w->limits.speed_min_kmh, false, w->io.ctx);
}

// Until the treadmill confirms a new target, a different telemetry speed is its lag
static void set_target(workout_t *w, float speed_kmh)
{
    w->target_kmh = speed_kmh;
    w->has_target = true;
    w->target_confirmed = false;
}

// The stop counts from the first packet with speed 0, so missing packets never end the workout
static void end_when_belt_stands_long(workout_t *w, uint32_t now_ms)
{
    if (!w->belt_standing) {
        w->belt_standing = true;
        w->belt_standing_since_ms = now_ms;
        return;
    }
    if (now_ms - w->belt_standing_since_ms < BELT_STOP_MS) return;

    w->state = WORKOUT_IDLE;
    w->io.log('I', "Pas zatrzymany — koniec treningu", w->io.ctx);
}

static void on_moving_belt_telemetry(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    record_hr(w, t, now_ms);

    bool below_min = t->speed_kmh < w->limits.speed_min_kmh;
    w->floor_kmh = below_min ? t->speed_kmh : w->limits.speed_min_kmh;
    if (t->speed_kmh <= w->limits.speed_max_kmh + MAX_SPEED_ECHO_KMH) {
        follow_console_speed(w, t->speed_kmh);
    }
}

// A standing elapsed time means a paused treadmill that repeats its last heart rate
static void record_hr(workout_t *w, const workout_telemetry_t *t, uint32_t now_ms)
{
    if (t->hr_bpm == 0) return;

    w->last_hr_packet_ms = now_ms;
    if (now_ms - w->last_elapsed_rise_ms <= HR_FRESH_MS) {
        hr_reg_add_sample(&w->regulator, t->hr_bpm, now_ms);
    }
}

static void follow_console_speed(workout_t *w, float speed_kmh)
{
    if (!w->has_target) return;

    float distance_kmh = fabsf(speed_kmh - w->target_kmh);
    if (!w->target_confirmed) {
        w->target_confirmed = distance_kmh <= CONFIRM_TOLERANCE_KMH;
        return;
    }
    if (distance_kmh > MANUAL_CHANGE_KMH) adopt_manual_change(w, speed_kmh);
}

static void adopt_manual_change(workout_t *w, float speed_kmh)
{
    set_target(w, speed_kmh);

    char text[LOG_TEXT_SIZE];
    snprintf(text, sizeof(text), "Ręczna zmiana prędkości: %.1f km/h", (double)speed_kmh);
    w->io.log('I', text, w->io.ctx);
}

void workout_on_disconnect(workout_t *w)
{
    if (w->state == WORKOUT_IDLE) return;

    if (w->state == WORKOUT_ARMED) {
        w->io.log('I', "Utracono bieżnię przed startem treningu", w->io.ctx);
    } else {
        w->io.log('E', "Utracono bieżnię w trakcie treningu — pas może dalej jechać", w->io.ctx);
    }
    w->state = WORKOUT_IDLE;
}

void workout_tick(workout_t *w, uint32_t now_ms)
{
    if (w->state != WORKOUT_RUNNING) return;

    if (running_ms(w, now_ms) >= w->plan.duration_s * MS_PER_S) {
        w->state = WORKOUT_FINISHED;
        command_min_speed(w);
        return;
    }
    if (w->telemetry_kmh <= STOPPED_SPEED_KMH) return;

    regulate(w, now_ms);
}

static void regulate(workout_t *w, uint32_t now_ms)
{
    hr_reg_input_t input = {
        .now_ms = now_ms,
        .current_kmh = w->telemetry_kmh,
        .floor_kmh = w->floor_kmh,
        .max_kmh = w->limits.speed_max_kmh,
    };
    float target_kmh;
    if (!hr_reg_step(&w->regulator, &input, &target_kmh)) return;

    set_target(w, target_kmh);
    w->io.set_speed(target_kmh, false, w->io.ctx);
}

static uint32_t running_ms(const workout_t *w, uint32_t now_ms)
{
    return now_ms - w->running_since_ms;
}

workout_status_t workout_get_status(const workout_t *w, uint32_t now_ms)
{
    workout_status_t status = { .state = w->state };
    if (w->state == WORKOUT_IDLE) return status;

    status.hr_low = w->plan.hr_low;
    status.hr_high = w->plan.hr_high;
    status.target_kmh = w->target_kmh;
    status.has_target = w->has_target;
    if (w->state == WORKOUT_ARMED) {
        status.remaining_s = w->plan.duration_s;
    } else if (w->state != WORKOUT_FINISHED) {
        uint32_t running_s = running_ms(w, now_ms) / MS_PER_S;
        status.remaining_s = running_s < w->plan.duration_s ? w->plan.duration_s - running_s : 0;
    }
    return status;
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
